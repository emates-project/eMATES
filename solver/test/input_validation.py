"""Batch input regressions. Keep known gaps narrow and observable."""
import csv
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


class BatchInputTest(unittest.TestCase):
    def simulate(self, *, ev=False, code=0, progress=30, **files):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            for name in ("network.txt", "mapPosition.txt"):
                shutil.copyfile(EXAMPLES / "Data1" / name, case / name)
            shutil.copytree(EXAMPLES / "Data1" / "signals", case / "signals")
            files.setdefault("init", "NUM_THREAD=1")
            files.setdefault("fixedGenerateTable", CAR)
            for key, value in files.items():
                (case / (key + ".txt")).write_text(value + "\n", encoding="ascii")
            args = [EXE, "-d", tmp + "/", "-r", "131", "-t", "30000", "-s", "-m", "-L",
                    "--no-generate-random-vehicle", "--no-cache-routing-read",
                    "--no-cache-routing-write"]
            if ev:
                args.append("--gen-ev")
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
                self.assertNotRegex(log, r"(?i)\[(?:warning|error)\]|(?:warning|error):")
                with trips.open(newline="") as stream:
                    row, = csv.reader(stream)
                self.assertEqual(row[:3], ["000000", "2-0", "1000"])
                self.assertEqual(len(row), 8)
                self.assertEqual(row[5:7], ["000001", "000003"])
                self.assertTrue(1000 < int(row[3]) <= 30000)
                self.assertGreater(float(row[7]), 0)
            return log

    def test_valid_od_and_example_weights(self):
        # #77. Isolate each shipped profile from the scenario's own OD tables.
        for name in ("Data5", "Data6"):
            with self.subTest(name=name):
                profile = (EXAMPLES / name / "vehicleRoutingParam.txt").read_text().strip()
                log = self.simulate(vehicleRoutingParam=profile)
                self.assertIn("NumParams: 1, 8\n0: 0,1,0,0,0,0,0,0,", log)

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
             "vehicleFamily.txt:1:", "expected a finite positive nominal EV capacity"),
        )
        for ev, files, *messages in cases:
            with self.subTest(messages=messages):
                log = self.simulate(ev=ev, code=1, progress=0, **files)
                for message in messages:
                    self.assertIn(message, log)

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
        log = self.simulate(
            code=1, progress=0, fixedGenerateTable="",
            network="1,11,10\n2,11,13\n10,212121,1,11,12\n11,1111,10,13\n"
                    "12,1111,13,10\n13,111111,11,2,12",
            mapPosition="1,-300,0,0\n2,500,0,0\n10,0,0,0\n11,100,200,0\n"
                        "12,100,-200,0\n13,200,0,0",
            unsignalizedIntersection="10\n11\n12\n13")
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

    # These cases describe current gaps. Promote each to a rejection/diagnostic
    # check when the corresponding issue is fixed. Never accept an arbitrary failure.
    def test_known_undefined_ev_not_rejected_at_startup(self):
        # #98. The second request lies beyond the horizon. Exercise table validation
        # without constructing an EV from an undefined type's fallback properties.
        log = self.simulate(ev=True, vehicleFamily=EV, csList="",
                            fixedGenerateTable=CAR + "\n31000,1,3,8-2,0")
        self.assertIn("(fixedGenerateTable.txt) ... done", log)
        self.assertNotIn("VehicleTypeProperty[8-2] not found", log)

    def test_known_late_origin_rejection(self):
        # #99. Currently rejected only at generation, exactly three seconds in.
        log = self.simulate(code=1, progress=3, fixedGenerateTable="3000,99,3,20,0")
        self.assertIn("Start[000099] not found", log)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
