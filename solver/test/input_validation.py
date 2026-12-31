"""Batch input regressions for startup diagnostics and valid controls."""
import csv
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest


EXAMPLES = Path(__file__).resolve().parents[2] / "examples"
EV_BASE = "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0"
EV = EV_BASE + ",50,2.2,0.3,0.01,0.9,8"
CAR = "1000,1,3,20,0"
DISCONNECTED = dict(
    network="1,11,10\n2,11,13\n10,212121,1,11,12\n11,1111,10,13\n"
            "12,1111,13,10\n13,111111,11,2,12",
    mapPosition="1,-300,0,0\n2,500,0,0\n10,0,0,0\n11,100,200,0\n"
                "12,100,-200,0\n13,200,0,0",
    unsignalizedIntersection="10\n11\n12\n13")


class BatchInputTest(unittest.TestCase):
    def simulate(self, *, ev=False, code=0, progress=30, expected_type="2-0",
                 fallback=None, network_source="Data1", expected_waypoints=None,
                 expected_warnings=(), counter_prefix=None, seed=131, **files):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            source = EXAMPLES / network_source
            for name in ("network.txt", "mapPosition.txt", "unsignalizedIntersection.txt"):
                if (source / name).exists():
                    shutil.copyfile(source / name, case / name)
            shutil.copytree(source / "signals", case / "signals")
            files.setdefault("init", "NUM_THREAD=1")
            files.setdefault("fixedGenerateTable", CAR)
            for key, value in files.items():
                (case / (key + ".txt")).write_text(value + "\n", encoding="ascii")
            args = [EXE, "-d", tmp + "/", "-r", str(seed), "-t", "30000", "-s", "-m", "-L",
                    "--no-generate-random-vehicle", "--no-cache-routing-read",
                    "--no-cache-routing-write"]
            if ev:
                args.append("--gen-ev")
            if counter_prefix is not None:
                args.remove("-m")
            result = subprocess.run(args, cwd=case, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=30,
                                    env=dict(os.environ, OMP_NUM_THREADS="1"),
                                    encoding="utf-8", errors="replace")
            log = re.sub(r"\x1b\[[\d;]*m", "", result.stdout)
            self.assertEqual(result.returncode, code, (files, log[-2000:]))
            self.assertEqual([int(s) for s in re.findall(r"^Time: (\d+) \[s\]", log, re.M)],
                             list(range(1, progress + 1)), (files, log[-2000:]))
            trips = case / "result" / "vehicleTrip.txt"
            if code:
                self.assertFalse(trips.exists() and trips.stat().st_size, files)
            else:
                clean = log
                if counter_prefix is not None:
                    path = case / "result" / "inst" / (counter_prefix + "000001.txt")
                    self.assertTrue(path.is_file(), path)
                    self.assertTrue(any(s[:1].isdigit() for s in path.read_text().splitlines()))
                for warning in expected_warnings:
                    lines = [line for line in clean.splitlines()
                             if "WARNING:" in line and warning in line]
                    self.assertEqual(len(lines), 1, (warning, clean[-1800:]))
                    clean = clean.replace(lines[0], "")
                if fallback:
                    notice = (f"WARNING: undefined vehicle type {expected_type}, "
                              f"using properties of {fallback}")
                    self.assertEqual(log.count(notice), 1)
                    clean = log.replace(notice, "")
                self.assertNotRegex(clean, r"(?i)\[(?:warning|error)\]|(?:warning|error):")
                with trips.open(newline="") as stream:
                    row, = csv.reader(stream)
                self.assertEqual(row[:3], ["000000", expected_type, "1000"])
                electric = ev and expected_type.startswith("8-")
                self.assertEqual(len(row), 19 if electric else 8)
                start = 13 if electric else 5
                self.assertEqual(row[start:start + 2], ["000001", "000003"])
                self.assertTrue(1000 < int(row[3]) <= 30000)
                self.assertGreater(float(row[start + 2]), 0)
                if expected_waypoints is not None:
                    with (case / "result" / "routeObservations.csv").open(newline="") as stream:
                        observation, = csv.DictReader(stream)
                    self.assertEqual(observation["requested_waypoints"], expected_waypoints)
                    self.assertEqual(observation["status"], "exited")
                if electric:
                    soc = float(row[17])
                    self.assertTrue(math.isfinite(soc) and 0 < soc <= 1, row)
            return log

    def test_typed_settings(self):
        header = "NUM_THREAD=1\n\n# third line\n"
        for bad in ("SPEED_LIMIT_SECTION=slow", "SPEED_LIMIT_SECTION=30km",
                    "SPEED_LIMIT_SECTION=1e999", "SPEED_LIMIT_SECTION=nan",
                    "SPEED_LIMIT_SECTION=2=3", "SPEED_LIMIT_SECTION=",
                    "FLAG_GEN_EV=0", "FLAG_STRICT_ROUTING=1", "FLAG_STRICT_ROUTING=yes",
                    "YELLOW_LOGIT_BETA=-0.1", "FLAG_YELLOW_LOGIT=maybe",
                    "YELLOW_REACTION_TIME=-1", "YELLOW_NORMAL_DECELERATION=0",
                    "YELLOW_NORMAL_DECELERATION=-2",
                    "LMRS_DISTANCE_M=0", "LMRS_TIME_S=-1", "LMRS_TIME_S=nan",
                    "LMRS_SYNC=-0.001", "LMRS_COOP=1.01", "LMRS_RELAXATION_S=0",
                    "LMRS_MAX_HEADWAY_S=inf", "LMRS_MIN_HEADWAY_S=0",
                    "DRIVER_HEADWAY_SPREAD_S=-0.1", "DRIVER_HEADWAY_SPREAD_S=0.7001",
                    "DRIVER_START_DELAY_MAX_S=-0.01", "DRIVER_START_DELAY_MAX_S=1e9",
                    "VIS_VIEW_SIZE=large", "NUM_THREAD=1.5", "MAX_TIME=-1", "MAX_TIME=1s",
                    "MAX_TIME=18446744073709551616"):
            with self.subTest(bad=bad):
                log = self.simulate(init=header + bad, code=1, progress=0)
                self.assertIn(f"init.txt:4: {bad}", log)
        for bad, key in (("LMRS_MIN_HEADWAY_S=1.6", "LMRS_MAX_HEADWAY_S"),
                         ("LMRS_COOP=0.4", "LMRS_SYNC"),
                         ("DRIVER_HEADWAY_SPREAD_S=0.3\nLMRS_MIN_HEADWAY_S=1.3",
                          "DRIVER_HEADWAY_SPREAD_S")):
            with self.subTest(bad=bad):
                log = self.simulate(init=header + bad, code=1, progress=0)
                self.assertIn(key, log)
        self.simulate(init=header + "LMRS_SYNC=0.9\nLMRS_COOP=1\nLMRS_MIN_HEADWAY_S=1.5\nLMRS_MAX_HEADWAY_S=1.7")
        for typo in ("SPEED_LIMIT_SECTOIN=30", "FLAG_STRICT_ROUTNG=true", "VIS_VIEW_SZE=1"):
            self.simulate(init=header + typo, expected_warnings=[f"init.txt:4: {typo} - unknown key"])
        self.simulate(init=header + "DATA_DIRECTORY=elsewhere",
                      expected_warnings=["init.txt:4: DATA_DIRECTORY=elsewhere - cannot reset"])
        self.simulate(init=header + "VIS_VIEW_SIZE=250\nVIS_SHOW_ANALOG_CLOCK=TrUe\n"
                      "VIS_BACKGROUND_CREDIT_STRING=123abc\nTRAM_SPEED_LIMIT=30\n"
                      "FLAG_STRICT_ROUTING=FaLsE\nSPEED_LIMIT_SECTION=60\nMAX_TIME=30000")
        for prefix in ("abc", "123abc", "001", "true"):
            with self.subTest(prefix=prefix):
                self.simulate(init=header + "RESULT_TRAFFIC_COUNTER_S_PREFIX=" + prefix,
                              trafficCounter="1,1,0,50,10000", counter_prefix=prefix)

    def test_ev_reserve_settings(self):
        for value in ("0", "-0.1", "1.1", "NaN", "inf", "0.3kWh"):
            with self.subTest(trigger=value):
                bad = f"EV_CHARGING_TRIGGER_SOC={value}"
                log = self.simulate(init=bad, code=1, progress=0)
                self.assertIn("EV_CHARGING_TRIGGER_SOC", log)
        for value in (0.09, 0.1):
            with self.subTest(trigger=value):
                log = self.simulate(ev=True, code=1, progress=0,
                                    init=f"EV_ROUTING_RESERVE_SOC=0.1\nEV_CHARGING_TRIGGER_SOC={value}")
                self.assertIn(f"charging search trigger {value} (EV_CHARGING_TRIGGER_SOC)", log)
        for value in (0.35, 1):
            self.simulate(ev=True, seed=1, vehicleFamily=EV, csList="", expected_type="8-1",
                          fixedGenerateTable="1000,1,3,8-1,0",
                          init=f"EV_ROUTING_RESERVE_SOC=0.25\nEV_CHARGING_TRIGGER_SOC={value}")

        # Resolve --gen-ev and the entire init file before comparing the reserve.
        disabled = "FLAG_CHECK_EV_ROUTE_ENERGY=false"
        for ev, value, flags in ((True, 0.2, "FLAG_GEN_EV=false"),
                                 (False, 0.5, "FLAG_GEN_EV=true"),
                                 (True, 1, disabled + "\nFLAG_SELECT_CS_QUANTITY=true")):
            with self.subTest(ev=ev, value=value, flags=flags):
                setting = f"EV_ROUTING_RESERVE_SOC={value}"
                log = self.simulate(ev=ev, init=f"{setting}\n{flags}", code=1, progress=0)
                self.assertIn(f"ERROR: {setting} must be below the charging search trigger 0.2", log)

        self.simulate(init="EV_ROUTING_RESERVE_SOC=0.5")
        for flags in (disabled, "FLAG_PROACTIVE_CHARGING=true", "EV_ROUTING_RESERVE_SOC=0.199"):
            with self.subTest(flags=flags):
                # Use a charged EV here. Low-SoC failures are checked in charging_feasibility.
                self.simulate(ev=True, seed=1, init=f"EV_ROUTING_RESERVE_SOC=0.5\n{flags}",
                              vehicleFamily=EV, csList="", expected_type="8-1",
                              fixedGenerateTable="1000,1,3,8-1,0")

    def test_valid_od_and_example_weights(self):
        # #77. Isolate each shipped profile from the scenario's own OD tables.
        for name in ("Data5", "Data6"):
            with self.subTest(name=name):
                profile = (EXAMPLES / name / "vehicleRoutingParam.txt").read_text().strip()
                log = self.simulate(vehicleRoutingParam=profile)
                self.assertIn("NumParams: 1, 8\n0: 0,1,0,0,0,0,0,1,", log)

    def test_profile_width_and_fallback(self):
        seven = "0,1,0,0,0,0,0"
        for profile, wait in ((seven, 1), (seven + ",0", 0), (seven + ",2", 2)):
            log = self.simulate(vehicleRoutingParam=profile)
            self.assertIn(f"NumParams: 1, 8\n0: {seven},{wait},", log)
        bad = "# comment\n\n1\n0,1,0,0,0\n0,1,0,0,0,0\n" + seven + ",0,1"
        warnings = [f"vehicleRoutingParam.txt:{line}: invalid routing parameter file format, "
                    f"got {width} columns" for line, width in enumerate((1, 5, 6, 9), 3)]
        fallback = "vehicleRoutingParam.txt: no valid routing profiles"
        log = self.simulate(vehicleRoutingParam=bad, expected_warnings=warnings + [fallback])
        self.assertIn("NumParams: 2, 8", log)
        log = self.simulate(vehicleRoutingParam=bad + "\n" + seven, expected_warnings=warnings)
        self.assertIn(f"NumParams: 1, 8\n0: {seven},1,", log)
        self.simulate(vehicleRoutingParam="# empty", expected_warnings=[fallback])
        self.assertIn("NumParams: 2, 8", self.simulate())

    def test_rejected_before_first_step(self):
        # #96, #79, #80. No crash, successful exit, partial trip or late failure.
        network = (EXAMPLES / "Data1" / "network.txt").read_text()
        cases = (
            (False, dict(network=network.replace("0,32323232", "0,11323232")),
             "section[000000000001] not supported"),
            (True, {}, "cannot open file", "csList.txt"),
            (True, dict(csList="3,2"), "csList.txt line 1 CS[3]", "expected id,capacity,kW"),
            (True, dict(csList="3,x,60"), "csList.txt line 1 CS[3]", "expected finite nonnegative"),
            (True, dict(csList="3,-1,60"), "csList.txt line 1 CS[3]", "nonnegative integer"),
            (True, dict(csList="3,2,-1"), "csList.txt line 1 CS[3]", "finite nonnegative"),
            (True, dict(csList="3,2,nan"), "csList.txt line 1 CS[3]", "finite nonnegative"),
            (True, dict(csList="3,2,inf"), "csList.txt line 1 CS[3]", "finite nonnegative"),
            (True, dict(csList="", vehicleFamily=EV_BASE),
             "vehicleFamily.txt:1:", "vehicleType=8-1 columns=10 expected=16 or 17"),
        )
        for ev, files, *messages in cases:
            with self.subTest(messages=messages):
                log = self.simulate(ev=ev, code=1, progress=0, **files)
                for message in messages:
                    self.assertIn(message, log)

    def test_vehicle_definition_width(self):
        # #80. Check definitions independently of generation-table references (#98).
        regular = EV_BASE.replace("8-1", "2-7").replace("1500", "0")
        articulated = EV.replace(",1500,", ",2,1500,")
        for definition, ev, expected in (
                (EV_BASE, True, "16 or 17"),
                (EV_BASE.replace(",1500,", ",1,1500,"), True, "16 or 17"),
                (EV.rsplit(",", 1)[0], True, "16 or 17"),
                (articulated + ",0", True, "16 or 17"),
                (EV.replace("8-1", "2-7"), True, "10 or 11"),
                (articulated.replace("8-1", "2-7"), False, "10 or 11"),
                (regular.rsplit(",", 1)[0], False, "10 or 11"),
                (regular + ",0,0", False, "10 or 11")):
            with self.subTest(definition=definition, ev=ev):
                log = self.simulate(ev=ev, code=1, progress=0, csList="",
                                    vehicleFamily="# comment\n\n" + definition)
                columns = definition.split(",")
                self.assertIn(f"vehicleFamily.txt:3: vehicleType={columns[0]} "
                              f"columns={len(columns)} expected={expected}", log)

        for definition, ev, kind, cars in (
                (regular.replace("2-7", "27"), False, "2-7", 1),
                (regular.replace(",0,3,", ",2,0,3,"), True, "2-7", 2),
                (EV.replace("8-1", "81"), True, "8-1", 1),
                (articulated, True, "8-1", 2),
                (EV_BASE, False, "8-1", 1),
                (EV_BASE.replace(",1500,", ",2,1500,"), False, "8-1", 2),
                (articulated, False, "8-1", 2)):
            with self.subTest(definition=definition, ev=ev):
                log = self.simulate(ev=ev, vehicleFamily=definition + " # valid",
                                    csList="", expected_type=kind,
                                    fixedGenerateTable=f"1000,1,3,{kind},0")
                self.assertIn(f"{kind}: (4.4, 1.83, 1.315/0), {cars}, (3, -5), (1, 0.5, 0)", log)

    def test_vehicle_definition_values(self):
        for column, invalid in (
                (0, ("8-", "8-1x", "8--1", "8-4294967296", "")),
                (1, ("0", "1m", "1e999")), (2, ("nan",)), (3, ("-1",)),
                (4, ("0", "-1")), (5, ("0",)), (6, ("5",)),
                (7, ("1.1",)), (8, ("",)), (9, ("-1",)),
                (10, ("0", "50kWh")), (11, ("0", "2 2")), (12, ("-0.1",)),
                (13, ("-0.01",)), (14, ("0", "1.1")), (15, ("0", "inf", "8x"))):
            for value in invalid:
                with self.subTest(column=column, value=value):
                    fields = EV.split(",")
                    fields[column] = value
                    log = self.simulate(ev=True, code=1, progress=0, csList="",
                                        vehicleFamily="\n" + ",".join(fields))
                    self.assertIn("vehicleFamily.txt:2: vehicleType=", log)

    def test_station_quantity(self):
        for key, value in (("TARGET_SOC", "1.01"), ("FINAL_SOC", "-1"),
                           ("PRICE_PER_KWH", "-1"), ("LATER_PRICE_PER_KWH", "inf"),
                           ("BUDGET_YEN", "-1"), ("LIMIT_SECONDS", "-0.01"),
                           ("YEN_PER_SECOND", "nan")):
            setting = f"CS_QUANTITY_{key}={value}"
            log = self.simulate(code=1, progress=0, init=setting)
            self.assertIn(setting, log)
            self.assertNotIn("read network", log)

    def test_station_wait_information(self):
        for key, value in (("CS_WAIT_OBSERVATION_INTERVAL_MS", "-1"),
                           ("CS_WAIT_DELIVERY_DELAY_MS", "0.5"),
                           ("CS_WAIT_MAX_AGE_MS", "4294967296"),
                           ("CS_WAIT_FALLBACK_SECONDS", "-0.01"),
                           ("CS_WAIT_FALLBACK_SECONDS", "nan"),
                           ("FLAG_DELAYED_CS_WAIT_INFO", "yes")):
            with self.subTest(key=key, value=value):
                log = self.simulate(code=1, progress=0, init=f"{key}={value}")
                self.assertIn(f"{key}={value}", log)
                self.assertNotIn("read network", log)

    def test_station_waiting_spaces(self):
        for extra in ("0", "3"):
            self.simulate(ev=True, csList=f"3,2,60,AUTO,0,0,BATTERY,1,{extra}")
        for extra in ("-1", "1.5", "3x", "2147483648", "nan", ""):
            with self.subTest(spaces=extra):
                log = self.simulate(ev=True, code=1, progress=0,
                                    csList=f"# site\n3,2,60,AUTO,0,0,BATTERY,1,{extra}")
                self.assertIn("csList.txt line 2 CS[3]", log)
                self.assertIn("waiting space count", log)

    def test_station_forecast_slots(self):
        key = "EV_COMM_PREDICTION_TIME_SLOT"
        # A normal destination and a two-way fast station, both with two ports.
        for station in ("3", "7"):
            case = dict(ev=True, csList=f"{station},2,60",
                        network="1,11,5\n5,1111,1,7\n7,1111,5,6\n6,1111,7,3\n3,11,6",
                        mapPosition="1,0,0,0\n5,50,0,0\n7,100,0,0\n6,150,0,0\n3,200,0,0",
                        unsignalizedIntersection="5\n6\n7")
            for value in ("1", "3", "3.0"):
                with self.subTest(station=station, slots=value):
                    self.simulate(init=f"NUM_THREAD=1\n{key}={value}", **case)
            for value in ("0", "-1", "1.5", "nan", "inf", "2147483648",
                          "1e999", "2abc", "", "1=2"):
                with self.subTest(station=station, slots=value):
                    log = self.simulate(code=1, progress=0, init=f"{key}={value}", **case)
                    self.assertIn(f"{key}={value}", log)
                    self.assertIn("expected a positive integer", log)
                    self.assertNotIn("read network", log)

    def test_disconnected_lane_stops_batch(self):
        # #97. Build succeeds but running the first loop must fail.
        log = self.simulate(code=1, progress=0, fixedGenerateTable="", **DISCONNECTED)
        self.assertIn("lane connectivity error occurred - cannot run simulation", log)
        self.assertIn("Simulation failed in loop 1", log)

    def test_station_ids(self):
        # #81. Normalize IDs, preserve physical line numbers and never overwrite.
        self.simulate(ev=True, csList="000003,2,60")
        for row, reason in (("99,2,60", "unknown station ID"),
                            ("3,2,60", "duplicate station ID"),
                            ("000003,1,30", "duplicate station ID"),
                            ("000003,2,60,AUTO,0,0,AC,0.9", "conflicting charging settings")):
            with self.subTest(row=row):
                log = self.simulate(ev=True, csList="# stations\n3,2,60\n\n" + row,
                                    code=1, progress=0)
                self.assertIn("csList.txt line 4 CS[", log)
                self.assertIn(reason, log)
                if row.startswith("99,"):
                    self.assertIn("CS[000099]", log)
                    self.assertIn("network.txt", log)
                else:
                    self.assertIn("duplicate station ID 000003, first registered on line 2", log)

    def test_station_topology(self):
        # #81. station-access and station-policy exercise through and terminal-adjacent cases.
        network = (EXAMPLES / "Data1" / "network.txt").read_text()
        for row, reason in (("3,32", "degree=0"),
                            ("3,1111,0", "degree=1"),
                            ("3,32,0,1", "degree=2"),
                            ("3,111111,0,1,2", "degree=3"),
                            ("3,11111111,0,1,2,4", "degree=4"),
                            ("3,1111,0,000000", "invalid neighbor 000000"),
                            ("3,1111,0,3", "invalid neighbor 000003"),
                            ("3,1111,0,99", "invalid neighbor 000099"),
                            ("3,1111,0,1", "missing reverse adjacency at 000001")):
            with self.subTest(row=row):
                log = self.simulate(ev=True, network=network.replace("3,32,0", row),
                                    csList="# stations\n3,2,60", code=1, progress=0)
                self.assertIn("csList.txt line 2 CS[000003]", log)
                self.assertIn(reason, log)

    def test_undefined_ev_rejected_at_startup(self):
        # #98. Even an out-of-horizon request is checked. Each run uses a new path.
        for ev in (True, False):
            for time in (1000, 31000):
                with self.subTest(ev=ev, time=time):
                    log = self.simulate(ev=ev, code=1, progress=0, vehicleFamily=EV,
                                        csList="", fixedGenerateTable=f"\n# EV\n{time},1,3,8-2,0")
                    self.assertIn("fixedGenerateTable.txt:3: vehicleType=8-2: undefined EV type", log)

        log = self.simulate(
            ev=True, code=1, progress=0, vehicleFamily=EV, csList="",
            fixedGenerateTable=CAR + "\n31000,1,3,8-2,0",
            generateTable="# general\n\n0,2000,1,3,1800,82,0",
            defaultGenerateTable="0,2000,1,3,1800,8-2,0",
            odGroup="O,1,1\n1", groupedGenerateTable="\n0,2000,G,1,N,3,1800,8-2,0")
        for table, line in (("fixedGenerateTable", 2), ("generateTable", 3),
                            ("defaultGenerateTable", 1), ("groupedGenerateTable", 2)):
            self.assertIn(f"{table}.txt:{line}: vehicleType=8-2: undefined EV type", log)

    def test_registered_ev_and_conventional_controls(self):
        # Equal intervals put exactly one vehicle on the road at 1 s in every table.
        for table, row in (("fixedGenerateTable", "1000,1,3,8-1,0"),
                           ("generateTable", "0,2000,1,3,1800,81,0"),
                           ("defaultGenerateTable", "0,2000,1,3,1800,8-1,0"),
                           ("groupedGenerateTable", "0,2000,G,1,N,3,1800,8-1,0")):
            with self.subTest(table=table):
                files = {"fixedGenerateTable": "", table: row}
                self.simulate(ev=True, vehicleFamily=EV, csList="", expected_type="8-1",
                              init="NUM_THREAD=1\nFLAG_GEN_VEHICLE_EQUAL_INTERVAL=true",
                              odGroup="O,1,1\n1", **files)
        self.simulate(vehicleFamily=EV, expected_type="8-1", fixedGenerateTable="1000,1,3,8-1,0")
        for kind, fallback in (("2-9", "2-0"), ("5-9", "5-0")):
            with self.subTest(kind=kind):
                self.simulate(ev=True, csList="", expected_type=kind, fallback=fallback,
                              fixedGenerateTable=f"1000,1,3,{kind},0")

    def test_generation_fields_before_first_step(self):
        # Check all four layouts in one batch, including multiple errors per row.
        log = self.simulate(
            code=1, progress=0,
            generateTable="# rows\n\n0,30s,1,3,1200veh,20,0\n"
                          "30000,0,1,3,-1200,2-1,0\n"
                          "1 0,30000,1,3,abc,2-,0\n"
                          "0,30000,1,3,1e400,2-4294967296,0",
            defaultGenerateTable="0,4294967296,1,3,inf,2-1x,0\n"
                                 "0,30000,1,3,1 200,2 0,0",
            fixedGenerateTable="1e3,1,3,car,0\n-1000,1,3,99-0,0\n"
                               "4294968296,1,3,2x,0\n4294967296,1,3,2-0,0",
            groupedGenerateTable="0,30000,N,1,N,3,nan,20,0\n"
                                 "1s,30000,N,99,N,3,,20,1,90")
        for table, line, fields in (
                ("generateTable", 3, ("end_ms=30s", "volume=1200veh")),
                ("generateTable", 4, ("end_ms=0", "volume=-1200")),
                ("generateTable", 5, ("begin_ms=1 0", "volume=abc", "vehicleType=2-")),
                ("generateTable", 6, ("volume=1e400", "vehicleType=2-4294967296")),
                ("defaultGenerateTable", 1, ("end_ms=4294967296", "volume=inf", "vehicleType=2-1x")),
                ("defaultGenerateTable", 2, ("volume=1 200", "vehicleType=2 0")),
                ("fixedGenerateTable", 1, ("time_ms=1e3", "vehicleType=car")),
                ("fixedGenerateTable", 2, ("time_ms=-1000", "vehicleType=99-0")),
                ("fixedGenerateTable", 3, ("time_ms=4294968296", "vehicleType=2x")),
                ("fixedGenerateTable", 4, ("time_ms=4294967296",)),
                ("groupedGenerateTable", 1, ("volume=nan",)),
                ("groupedGenerateTable", 2, ("begin_ms=1s", "volume=", "origin=99", "waypoint[1]=90"))):
            for field in fields:
                self.assertIn(f"{table}.txt:{line}: {field}:", log)

    def test_generation_scaling_and_time_bounds(self):
        # Reject a negative input even if scaling by zero would mask it.
        for factor, rate in (("0", "-1"), ("-1", "1200"), ("2", "1e308")):
            with self.subTest(factor=factor, rate=rate):
                log = self.simulate(code=1, progress=0, init=f"NUM_THREAD=1\nTABLED_OD_FACTOR={factor}",
                                    generateTable=f"0,30000,1,3,{rate},20,0")
                self.assertIn(f"generateTable.txt:1: volume={rate}:", log)
        # The upper bound is valid. Neither a zero rate nor an event beyond
        # the horizon should add any vehicles to the control trip.
        self.simulate(fixedGenerateTable=CAR + "\n4294967295,1,3,20,0",
                      generateTable="0,4294967295,1,3,0,2-1,0\n"
                                    "4294967295,4294967295,1,3,100,2-1,0")

    def test_generation_references_before_first_step(self):
        # #99. Check the original four failures independently, including rows
        # that would only be reached at the end of the run.
        cases = (
            (dict(fixedGenerateTable="30000,99,3,20,0"), "fixedGenerateTable.txt:1: origin=99:"),
            (dict(fixedGenerateTable="1000,1,3,20,1,99"),
             "fixedGenerateTable.txt:1: waypoint[1]=99:"),
            (dict(groupedGenerateTable="0,60000,P,7,P,7,1800,20,0"),
             "groupedGenerateTable.txt:1: pair=7:"),
            (dict(odGroup="O,1,1\n99", groupedGenerateTable="0,60000,G,1,N,3,1800,20,0"),
             "odGroup.txt:2: origin=99:"),
        )
        for files, message in cases:
            with self.subTest(message=message):
                self.assertIn(message, self.simulate(code=1, progress=0, **files))

    def test_report_all_invalid_references(self):
        log = self.simulate(
            code=1, progress=0, ev=True, csList="", vehicleFamily=EV,
            fixedGenerateTable="# comment\n\n1000,0,3,8-2,2,91,92\n31000,1,0,20,0",
            defaultGenerateTable="0,60000,1,99,1800,20,0",
            generateTable="0,60000,98,3,1800,20,0",
            odGroup="OD,7,1\n99,0",
            groupedGenerateTable="0,60000,G,1,G,2,1800,20,1,90")
        for fragment in ("fixedGenerateTable.txt:3: origin=0:",
                         "fixedGenerateTable.txt:3: waypoint[1]=91:",
                         "fixedGenerateTable.txt:3: waypoint[2]=92:",
                         "fixedGenerateTable.txt:3: vehicleType=8-2:",
                         "fixedGenerateTable.txt:4: destination=0:",
                         "defaultGenerateTable.txt:1: destination=99:",
                         "generateTable.txt:1: origin=98:",
                         "odGroup.txt:2: origin=99:", "odGroup.txt:2: destination=0:",
                         "groupedGenerateTable.txt:1: originGroup=1:",
                         "groupedGenerateTable.txt:1: destinationGroup=2:",
                         "groupedGenerateTable.txt:1: waypoint[1]=90:"):
            self.assertIn(fragment, log)

    def test_historical_demand_errors(self):
        # Restore the old invalid rows in temporary copies only.
        cases = (
            ("Data3", "0,300000,4,1,300,2-1,1,21\n0,300000,9,1,300,2-1,2,13,14",
             "1: destination=1:", "1: waypoint[1]=21:", "2: destination=1:"),
            ("Data5", "# comment\n# comment\n0,86400000,30,49,500,20,0",
             "3: origin=30:", "3: destination=49:"),
        )
        for source, rows, *messages in cases:
            with self.subTest(source=source):
                log = self.simulate(code=1, progress=0, network_source=source,
                                    generateTable=rows, fixedGenerateTable="")
                for message in messages:
                    self.assertIn("generateTable.txt:" + message, log)

    def test_group_kinds_pairs_and_weights(self):
        cases = (
            (dict(odGroup="D,1,1\n3", groupedGenerateTable="0,2000,G,1,N,3,1800,20,0"),
             "originGroup=1:"),
            (dict(odGroup="O,1,1\n1", groupedGenerateTable="0,2000,N,1,G,1,1800,20,0"),
             "destinationGroup=1:"),
            (dict(odGroup="OD,7,1\n1,3", groupedGenerateTable="0,2000,P,7,P,8,1800,20,0"),
             "pair=P,7,P,8:"),
            (dict(odGroup="OD,7,1\n1,3", groupedGenerateTable="0,2000,N,1,P,7,1800,20,0"),
             "pair=N,1,P,7:"),
            (dict(groupedGenerateTable="0,2000,X,1,N,3,1800,20,0"), "originMode=X:"),
            (dict(odGroup="X,1,1\n1"), "kind=X:"),
            (dict(odGroup="O,1,2\n1\nD,2,1\n3"), "missing 1 member"),
            (dict(odGroup="D,3,0"), "memberCount=0:"),
            (dict(odGroup="OD,1,1\n1,3\nOD,000001,1\n2,4"), "duplicate group"),
            (dict(odGroup="O,1,1\n1", init="NUM_THREAD=1\nDEFAULT_TRAFFIC_VOLUME_NORMAL=0"),
             "no usable selection weight"),
            (dict(odGroup="OD,1,1\n1,3", init="NUM_THREAD=1\nDEFAULT_TRAFFIC_VOLUME_WIDE=0"),
             "no usable selection weight"),
            (dict(odGroup="O,1,2\n1\n2", init="NUM_THREAD=1\nDEFAULT_TRAFFIC_VOLUME_NORMAL=1500000000"),
             "no usable selection weight"),
            (dict(odNodeExclusion="D,2\nD,3\nD,4", fixedGenerateTable="1000,1,******,20,0"),
             "no usable destination weight"),
        )
        for files, message in cases:
            with self.subTest(files=files):
                self.assertIn(message, self.simulate(code=1, progress=0, **files))

    def test_valid_demand_references(self):
        self.simulate(fixedGenerateTable="1000,1,3,20,1,0")
        self.simulate(fixedGenerateTable="1000,1,******,20,0", odNodeExclusion="D,2\nD,4")
        for od in ("G,1,N,3", "g,1,g,1", "p,7,P,000007", "G,1,N,******"):
            with self.subTest(od=od):
                self.simulate(fixedGenerateTable="", odGroup="O,1,1\n1\nD,1,1\n3\nOD,7,1\n1,3",
                              odNodeExclusion="D,2\nD,4",
                              init="NUM_THREAD=1\nFLAG_GEN_VEHICLE_EQUAL_INTERVAL=true",
                              groupedGenerateTable=f"0,2000,{od},1800,20,1,0")

    def test_waypoint_order(self):
        # Put the larger ID first to catch any reordering during normalization.
        for table, prefix in (("generateTable", "0,2000,1,3,1800,20"),
                              ("defaultGenerateTable", "0,2000,1,3,1800,20"),
                              ("fixedGenerateTable", "1000,1,3,20"),
                              ("groupedGenerateTable", "0,2000,N,1,N,3,1800,20")):
            for suffix, expected in ((",0", ""), (",2,7,000005", "000007|000005")):
                with self.subTest(table=table, suffix=suffix):
                    self.simulate(
                        expected_waypoints=expected,
                        init="NUM_THREAD=1\nFLAG_GEN_VEHICLE_EQUAL_INTERVAL=true\n"
                             "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
                        network="1,11,7\n7,1111,1,5\n5,1111,7,3\n3,11,5",
                        mapPosition="1,0,0,0\n7,60,0,0\n5,120,0,0\n3,180,0,0",
                        unsignalizedIntersection="7\n5",
                        **{"fixedGenerateTable": "", table: prefix + suffix})

    def test_waypoint_count_checked_before_lookup(self):
        for table, row in (("generateTable", "0,2000,1,3,1800,20"),
                           ("defaultGenerateTable", "0,2000,1,3,1800,20"),
                           ("fixedGenerateTable", "1000,1,3,20"),
                           ("groupedGenerateTable", "0,2000,N,1,N,3,1800,20")):
            for suffix in ("", ",-1", ",1,0,2", ",2,0", ",0,3"):
                with self.subTest(table=table, suffix=suffix):
                    log = self.simulate(code=1, progress=0, **{table: row + suffix})
                    self.assertIn(f"{table}.txt:1: waypointCount=", log)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
