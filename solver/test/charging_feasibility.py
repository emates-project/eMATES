"""Check charging feasibility, alternative routes and failed plans (#250, #56–58, #296–297)."""

import csv
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from cache_approach import count
from routing_fixture import data3_fast_stations, rows, simulate


def prepare_case(case, capacity, *settings):
    def write(name, *lines):
        (case / (name + ".txt")).write_text("\n".join(lines) + "\n")

    write("init", "NUM_THREAD=1", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true", *settings)
    write("vehicleFamily", f"8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,{capacity},2.2,0.3,0.01,0.9,8")
    return write


def station_geometry(write, goal_x):
    write("mapPosition", "0,0,0,0", "1,1700,0,0", "2,1800,0,0", "21,1800,100,0",
          "19,1900,100,0", "22,2000,100,0", "3,2000,0,0", f"10,{goal_x},0,0")
    write("unsignalizedIntersection", "1", "2", "21", "19", "22", "3")


def station_trip(write, goal_x=2600, on_route=False, station="19,2,60"):
    # Low SoC at 1, then either 2-3 or a 200 m detour via 2-21-19-22-3.
    # Removing 2-3 makes service and pass-through share the same road.
    junctions = (("2,1111,1,21", "3,1111,22,10") if on_route else
                 ("2,111111,1,3,21", "3,111111,2,10,22"))
    write("network", *junctions, "0,11,1", "1,1111,0,2", "21,1111,2,19",
          "19,1111,21,22", "22,1111,19,3", "10,11,3")
    station_geometry(write, goal_x)
    write("fixedGenerateTable", "1000,0,10,8-1,0")
    write("csList", station)


def two_roads(write, weights, *, station=False, shared_approach=False, offset=800):
    # By default 2-3 is 600 m at 10 km/h and the bypass via 4 and 5 runs at 60 km/h.
    if shared_approach:
        offset = 400
        # Both routes enter 6 from 3, with different arrival times and energy.
        tail = ("3,111111,2,6,5", "6,1111,3,19", "19,1111,6,20", "20,1111,19,10", "10,11,20")
        positions = ("6,5200,0,0", "19,5950,0,0", "20,6050,0,0", "10,6650,0,0")
        junctions = ("6", "19", "20")
    elif station:
        tail = ("3,111111,2,19,5", "19,1111,3,20", "20,1111,19,10", "10,11,20")
        positions = ("19,5200,0,0", "20,5300,0,0", "10,5500,0,0")
        junctions = ("19", "20")
    else:
        tail = ("3,111111,2,10,5", "10,11,3")
        positions = ("10,5300,0,0",)
        junctions = ()
    write("network", "0,11,1", "1,1111,0,2", "2,111111,1,3,4", "4,1111,2,5",
          "5,1111,4,3", *tail)
    write("mapPosition", "0,0,0,0", "1,4300,0,0", "2,4500,0,0", f"4,4500,{offset},0",
          f"5,5100,{offset},0", "3,5100,0,0", *positions)
    write("unsignalizedIntersection", "1", "2", "3", "4", "5", *junctions)
    write("speedLimit", "2,3,10")
    write("evAuxiliary", "8-1,200")
    write("csList", "19,2,60" if station else "")
    write("vehicleRoutingParam", weights)


def fast_corridor(write, branch=False):
    tail = ("20,111111,21,10,22", "22,11,20") if branch else ("20,1111,21,10",)
    write("network", "0,11,1", "1,1111,0,2", "2,1111,1,19", "19,1111,2,21",
          "21,1111,19,20", *tail, "10,11,20")
    side = ("22,4450,200,0",) if branch else ()
    write("mapPosition", "0,0,0,0", "1,1950,0,0", "2,2050,0,0", "19,2150,0,0",
          "21,2250,0,0", "20,4450,0,0", "10,4550,0,0", *side)
    write("unsignalizedIntersection", "1", "2", "19", "21", "20")
    write("vehicleRoutingParam", "0,1,0,0,0,1,0,1")
    write("csList", "19,1,45,ALLOW,0,0", "21,1,45,ALLOW,0,0")


class ChargingCase(unittest.TestCase):
    def simulate_case(self, case, duration, *, cache=False, read=False, seed=1):
        cache_options = ["--cache-routing-probability", "1"] if cache else []
        return subprocess.run(
            [EXE, "-d", str(case) + "/", "-r", str(seed), "-t", str(duration), "-s", "-m", "-L",
             "--gen-ev", "--no-generate-random-vehicle", *cache_options,
             "--cache-routing-read" if read else "--no-cache-routing-read",
             "--cache-routing-write" if cache else "--no-cache-routing-write"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=90,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def check_run(self, case, duration, *, strict=False, cache=False, read=False, seed=1):
        proc = self.simulate_case(case, duration, cache=cache, read=read, seed=seed)
        self.assertEqual(proc.returncode, 1 if strict else 0, proc.stdout[-2000:])
        result = case / "result"
        with (result / "routeObservations.csv").open(newline="") as stream:
            observations = list(csv.DictReader(stream))
        with (result / "routeEvents.csv").open(newline="") as stream:
            stops = [e for e in csv.DictReader(stream) if e["event"] == "routing_stopped"]
        failed = [o for o in observations if o["status"] == "routing_failed"]
        diagnostics = re.findall(
            r"(WARNING|ERROR): no feasible charging plan: vehicle=(\d+) "
            r"reason=battery_infeasible remaining_j=[\d.e+-]+ section=\d+ time_ms=(\d+) "
            r"reserve_j=[\d.e+-]+",
            proc.stdout)
        self.assertCountEqual(
            diagnostics, [("ERROR" if strict else "WARNING", o["vehicle_id"], o["recorded_ms"])
                          for o in failed])
        self.assertCountEqual(
            [(e["vehicle_id"], e["time_ms"], e["reason"]) for e in stops],
            [(o["vehicle_id"], o["recorded_ms"], "battery_infeasible") for o in failed])
        summary = re.findall(r"WARNING: isolated charging plan failures: (\d+)", proc.stdout)
        self.assertEqual(summary, [str(len(failed))] if failed and not strict else [])
        if strict:
            self.assertIn("ERROR: strict routing stopped:", proc.stdout)
        else:
            step, unit = map(int, (result / "runInfo.txt").read_text().split())
            self.assertEqual(step * unit, duration)
            self.assertNotIn("ERROR: routing stopped:", proc.stdout)
            trips = list(rows(result / "vehicleTrip.txt"))
            by_id = {trip[0]: trip for trip in trips}
            self.assertEqual(len(trips), len(by_id))
            self.assertCountEqual([o["vehicle_id"] for o in observations], by_id.keys())
            for obs in failed:
                trip = by_id[obs["vehicle_id"]]
                self.assertEqual(obs["actual_exit"], "")
                self.assertEqual(len(trip), 8)
                self.assertEqual(trip[3], "******")
                self.assertEqual(int(trip[2]) + int(trip[4]), int(obs["recorded_ms"]))
                self.assertLess(int(obs["recorded_ms"]), duration)
        return observations, proc.stdout


class ChargingFeasibilityTest(ChargingCase):
    def check_trip(self, *settings, goal_x=2600, on_route=False, weights=None,
                   charge=True, cache=False, saved=None, infeasible=False,
                   limits=(), station="19,2,60"):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            write = prepare_case(case, 0.4, *settings)
            station_trip(write, goal_x, on_route, station)
            if limits:
                write("speedLimit", *limits)
            if weights:
                write("vehicleRoutingParam", weights)
            path = case / "cache" / "route.txt"
            if cache:
                path.parent.mkdir()
                write("vehicleRoutingPrefRank", "1,1")
                if saved is not None:
                    path.write_bytes(saved)
            observations, log = self.check_run(case, 250000, cache=cache, read=saved is not None)
            result = case / "result"
            obs, = observations
            for key in ("requested_goal", "final_goal"):
                self.assertEqual(obs[key], "000010", obs)
            self.assertEqual(obs["goal_changes"], "0")
            if infeasible:
                self.assertEqual(obs["status"], "routing_failed", obs)
                self.assertEqual(obs["actual_exit"], "")
                # Removing the station also changes the seeded initial SoC.
                first_failure = "000003000010" if station else "000002000003"
                self.assertRegex(log, r"no feasible charging plan: vehicle=\d+ "
                                 r"reason=battery_infeasible remaining_j=[\d.e+-]+ section="
                                 + first_failure)
                if station:
                    self.assertRegex(log, r"CS 000019 reason=battery_infeasible "
                                     r"remaining_j=[\d.e+-]+ section=000003000010")
                self.assertNotIn("entered CS Veh:", log)
                return
            self.assertEqual(obs["status"], "exited", obs)
            self.assertEqual(obs["actual_exit"], obs["requested_goal"])
            trip, = rows(result / "vehicleTrip.txt")
            self.assertEqual(len(trip), 19)
            self.assertEqual(trip[0], obs["vehicle_id"])
            self.assertEqual(trip[3], obs["recorded_ms"])
            self.assertEqual(trip[16], "000019" if charge else "")
            self.assertEqual(int(trip[11]) > 0, charge)
            if weights == "0,0,0,0,0,0,0,0":
                scores = re.findall(r"search CS veh \d+ CS (\d+) cost (\S+)", log)
                self.assertEqual(scores, [("000019", "0"), ("000010", "0")])
            if not charge:
                self.assertTrue(0 < float(trip[17]) < 0.02)
            if "RECEIVE_WAITING_INFO_RATE=1" in settings:
                choices = re.findall(rf"selected CS Veh: {trip[0]} CS: (\S+)", log)
                self.assertGreater(len(choices), 1, log[-2000:])
                self.assertEqual(set(choices), {"000019"})
            if cache:
                return path.read_bytes()

    def test_detour_and_reselection(self):
        for settings in ((), ("RECEIVE_WAITING_INFO_RATE=1",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=SUM_COST",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=COST",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=EUCLID",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=RANDOM",)):
            with self.subTest(settings=settings):
                self.check_trip(*settings)

    def test_on_route_station(self):
        for service in (0, 1):
            with self.subTest(service=service):
                self.check_trip(on_route=True, weights=f"0,1,0,0,0,{service},0")

    def test_near_destination_and_reserve(self):
        self.check_trip(goal_x=2100, charge=False)
        self.check_trip("EV_ROUTING_RESERVE_SOC=0.02", goal_x=2100)
        self.check_trip("EV_ROUTING_RESERVE_SOC=0.02", "FLAG_CHECK_EV_ROUTE_ENERGY=false",
                        goal_x=2100, charge=False)
        self.check_trip("CS_SEARCH_STRATEGY_ORDINAL=EUCLID", goal_x=2100,
                        station="19,2,0", charge=False)
        # Both plans feasible and tied. Preserve the original order.
        self.check_trip(goal_x=2100, weights="0,0,0,0,0,0,0,0")

    def test_restriction_expires_before_projected_entry(self):
        # The onward road is empty. Its current 3 km/h fallback must not
        # cap the forecast after expiry and wrongly rule out the station.
        self.check_trip(limits=("0,150000,3,10,3",))

    def test_all_plans_infeasible(self):
        # Even an 80% departure from station 19 cannot cover the last 4 km.
        self.check_trip(goal_x=6000, infeasible=True)
        # No random draw and no unexamined direct fallback.
        self.check_trip("CS_SEARCH_STRATEGY_ORDINAL=RANDOM", station="", infeasible=True)
        # Service delays entry to the last section past 150 s. At 3 km/h
        # the auxiliaries alone require more than an 80% departure provides.
        self.check_trip(limits=("150000,300000,3,10,3",), infeasible=True)

    def test_departure_acceleration(self):
        # 80% of 450 Wh minus 10% reserve leaves 315 Wh to reach a station.
        # The first station takes ~320 Wh, including the launch from rest.
        for enabled, capacity in ((False, .45), (True, .45), (True, .6)):
            with self.subTest(acceleration=enabled, kWh=capacity), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, capacity, "FLAG_PROACTIVE_CHARGING=true",
                                     "EV_ROUTING_RESERVE_SOC=0.1", "RECEIVE_WAITING_INFO_RATE=1",
                                     f"FLAG_FORECAST_EV_ACCELERATION={str(enabled).lower()}")
                fast_corridor(write)
                write("fixedGenerateTable", "1000,0,10,8-1,0")
                (ev,), log = self.check_run(case, 800000)
                if capacity == .45:
                    self.assertEqual(ev["status"], "routing_failed")
                    self.assertEqual(ev["recorded_ms"] == "1000", enabled)
                    self.assertNotIn("entered CS Veh:", log)
                else:
                    self.assertEqual(ev["status"], "exited")
                    self.assertEqual(log.count("entered CS Veh:"), 1)

    def test_passed_stations_on_final_corridor(self):
        # A direct shortfall occurs on 21 -> 20 or later on 20 -> 10 after
        # charging. Both upstream stops are optional and cannot be revisited.
        for capacity, strict, branch, actions in (
                (0.6, False, False, False), (0.45, False, False, False),
                (0.6, True, False, False), (0.6, False, True, False),
                (0.6, False, False, True), (0.6, True, False, True)):
            with self.subTest(kWh=capacity, strict=strict, branch=branch, actions=actions), \
                    tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                settings = ["RECEIVE_WAITING_INFO_RATE=1", "FLAG_DELAYED_CS_WAIT_INFO=true",
                            f"FLAG_COMPARE_CHARGING_ACTIONS={str(actions).lower()}",
                            "RUN_INFO_INTERVAL_MS=60000",
                            "CS_WAIT_OBSERVATION_INTERVAL_MS=1000", "CS_WAIT_DELIVERY_DELAY_MS=60000",
                            "CS_WAIT_FALLBACK_SECONDS=0", f"FLAG_STRICT_ROUTING={str(strict).lower()}"]
                if capacity == 0.45:
                    settings += ["FLAG_SELECT_CS_QUANTITY=true", "CS_SELECTION_RULE=TOP_K_LOGIT",
                                 "CS_LOGIT_K=2", "CS_LOGIT_TEMPERATURE=30"]
                write = prepare_case(case, capacity, *settings)
                fast_corridor(write, branch)
                write("fixedGenerateTable", *(f"{1000+6000*i},0,10,8-1,0" for i in range(12)))
                if strict or branch:
                    proc = self.simulate_case(case, 800000)
                    self.assertEqual(proc.returncode, 1, proc.stdout[-2000:])
                    self.assertRegex(proc.stdout,
                                     r"ERROR: no feasible charging plan: vehicle=\d+ reason=no_route")
                    self.assertNotIn("WARNING: isolated charging plan failures:", proc.stdout)
                    continue
                obs, log = self.check_run(case, 800000)
                self.assertEqual(len(obs), 12)
                self.assertTrue(all(o["status"] in ("exited", "stranded", "routing_failed")
                                    for o in obs))
                failed = {o["vehicle_id"] for o in obs if o["status"] == "routing_failed"}
                for station, reason in (("000019", "no_route"), ("000021", "no_route"),
                                        ("000010", "battery_infeasible")):
                    failed &= set(re.findall(rf"rejected CS veh (\d+) CS {station} reason={reason}", log))
                self.assertTrue(failed, log[-2000:])
                if capacity == 0.45:
                    self.assertTrue(failed & set(re.findall(r"entered CS Veh: (\d+)", log)))

    def test_mixed_fleet(self):
        # Compare the same 60 departures in both modes, up to the first failure.
        # Subsequent EVs can arrive, physically deplete, or fail their own plan.
        def run(strict):
            with tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 0.43, f"FLAG_STRICT_ROUTING={str(strict).lower()}")
                write("network", "0,11,1", "1,1111,0,2", "2,111111,1,3,21",
                      "21,1111,2,19", "19,1111,21,22", "22,1111,19,3",
                      "3,111111,2,10,22", "10,11,3")
                station_geometry(write, 2100)
                write("csList", "19,4,60")
                write("fixedGenerateTable", *(f"{1000 + i * 5000},0,10,{kind},0"
                                              for i, kind in enumerate(["8-1", "2-1"] * 30)))
                return self.check_run(case, 600000, strict=strict)[0]

        normal = run(False)
        evs = [o for o in normal if o["vehicle_type"] == "8-1"]
        other = [o for o in normal if o["vehicle_type"] != "8-1"]
        self.assertEqual((len(evs), len(other)), (30, 30))
        for o in normal:
            self.assertEqual(o["requested_goal"], "000010")
            self.assertEqual(o["final_goal"], o["requested_goal"])
            self.assertEqual(o["goal_changes"], "0")
            if o["status"] == "exited":
                self.assertEqual(o["actual_exit"], o["requested_goal"])
            else:
                self.assertEqual(o["vehicle_type"], "8-1")
                self.assertIn(o["status"], ("stranded", "routing_failed"))
                self.assertEqual(o["actual_exit"], "")
        failures = [o for o in evs if o["status"] == "routing_failed"]
        self.assertTrue(failures)
        first = min(failures, key=lambda o: int(o["recorded_ms"]))
        self.assertTrue(any(int(o["recorded_ms"]) > int(first["recorded_ms"]) for o in other))
        strict = run(True)
        stopped, = [o for o in strict if o["status"] == "routing_failed"]
        self.assertEqual(stopped["recorded_ms"], "308300")
        self.assertEqual(stopped, first)
        self.assertTrue(any(o["status"] == "interrupted" for o in strict))

    def test_power_basis_changes_onward_arrival(self):
        # A synthetic low efficiency moves only the AC-limited service into
        # the restrictive time window on the final section.
        limits = ("210000,400000,3,10,3",)
        self.check_trip(limits=limits, station="19,2,60,AUTO,0,0,BATTERY,0.12")
        self.check_trip(limits=limits, station="19,2,60,AUTO,0,0,AC,0.12", infeasible=True)

    def test_recheck_at_actual_departure(self):
        # Entry to 3-10 is predicted at 159.164 s before service, then at
        # 160.542 s with the real departure time and the full 19-22 section.
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            station_trip(prepare_case(case, 0.4))
            (control,), _ = self.check_run(case, 250000)
            self.assertEqual((control["status"], control["actual_exit"]), ("exited", "000010"))
            trip, = rows(case / "result" / "vehicleTrip.txt")
            self.assertEqual(trip[16], "000019")
            departure = trip[7]
            self.assertGreater(int(departure), int(trip[6]))

        for strict in (False, True):
            with self.subTest(strict=strict), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 0.4, f"FLAG_STRICT_ROUTING={str(strict).lower()}")
                station_trip(write)
                write("speedLimit", "160000,1200000,3,10,3")
                (obs,), log = self.check_run(case, 200000, strict=strict)
                self.assertEqual(obs["status"], "routing_failed", obs)
                self.assertEqual(obs["recorded_ms"], departure)
                self.assertEqual((obs["final_goal"], obs["actual_exit"]), ("000010", ""))
                self.assertEqual(obs["goal_changes"], "0")
                self.assertEqual(log.count("entered CS Veh:"), 1)
                failure = re.search(r"no feasible charging plan: vehicle=\d+ "
                                    r"reason=battery_infeasible remaining_j=([\d.e+-]+) "
                                    r"section=000003000010", log)
                self.assertIsNotNone(failure)
                self.assertAlmostEqual(float(failure[1]), 0.4 * 3600000 * 0.8, delta=1)

    def test_configurable_search_trigger(self):
        # Seed 1 reaches the station area before the default trigger. Raising
        # only the request threshold gives it a decision before the last port.
        for trigger in (None, 0.2, 0.35):
            with self.subTest(trigger=trigger), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                settings = [] if trigger is None else [f"EV_CHARGING_TRIGGER_SOC={trigger}"]
                write = prepare_case(case, 0.6, "EV_ROUTING_RESERVE_SOC=0.1",
                                     "RUN_INFO_INTERVAL_MS=60000", "RECEIVE_WAITING_INFO_RATE=1",
                                     "FLAG_DELAYED_CS_WAIT_INFO=true", "CS_WAIT_DELIVERY_DELAY_MS=60000",
                                     *settings)
                fast_corridor(write)
                write("fixedGenerateTable", "1000,0,10,8-1,0")
                (ev,), log = self.check_run(case, 800000)
                expected = "exited" if trigger == 0.35 else "stranded"
                self.assertEqual(ev["status"], expected)
                self.assertEqual(log.count("entered CS Veh:"), int(expected == "exited"))

    def test_reserve_at_first_decision(self):
        # Seed 105 starts at exactly 20%. At the first on-road check it has
        # already used more than the 0.1% gap between the trigger and 0.199.
        for reserve, proactive in ((0, False), (0.1, False), (0.19, False),
                                   (0.199, False), (0.2, True)):
            with self.subTest(reserve=reserve, proactive=proactive), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                data3_fast_stations(case)
                write = prepare_case(case, 50, f"EV_ROUTING_RESERVE_SOC={reserve}",
                                     f"FLAG_PROACTIVE_CHARGING={str(proactive).lower()}")
                write("fixedGenerateTable", "1000,0,4,8-1,0", "30000,0,4,2-1,0")
                observations, log = self.check_run(case, 150000, seed=105)
                ev, = [o for o in observations if o["vehicle_type"] == "8-1"]
                car, = [o for o in observations if o["vehicle_type"] == "2-1"]
                # Early retirement changes the traffic seen by the following car.
                self.assertEqual((car["status"], car["recorded_ms"]),
                                 ("exited", "102100" if proactive else "104100"))
                if reserve <= 0.19:
                    self.assertEqual((ev["status"], ev["recorded_ms"]), ("exited", "102100"))
                    trip, = [r for r in rows(case / "result" / "vehicleTrip.txt") if r[0] == ev["vehicle_id"]]
                    self.assertAlmostEqual(float(trip[17]), 0.196510, places=5)
                    continue
                self.assertEqual(ev["status"], "routing_failed")
                self.assertEqual(ev["recorded_ms"], "1000" if proactive else "79100")
                failure = re.search(r"WARNING: no feasible charging plan: .*?remaining_j=([\d.e+-]+) "
                                    r".*?reserve_j=([\d.e+-]+)", log)
                self.assertIsNotNone(failure)
                self.assertAlmostEqual(float(failure[1]), 36e6 if proactive else 35.706e6, delta=500)
                self.assertAlmostEqual(float(failure[2]), 50 * 3600000 * reserve, delta=1)

    def test_strict_departure_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            data3_fast_stations(case)
            write = prepare_case(case, 50, "EV_ROUTING_RESERVE_SOC=0.2",
                                 "FLAG_PROACTIVE_CHARGING=true", "FLAG_STRICT_ROUTING=true")
            write("fixedGenerateTable", "1000,0,4,8-1,0", "30000,0,4,2-1,0")
            (ev,), _ = self.check_run(case, 150000, strict=True, seed=105)
            self.assertEqual((ev["status"], ev["recorded_ms"]), ("routing_failed", "1000"))

    def test_invalid_reserve(self):
        for value in ("-0.01", "1.01", "nan", "inf", "2%", "invalid", "", "0=2"):
            with self.subTest(value=value):
                result = simulate(EXE, init=(f"EV_ROUTING_RESERVE_SOC={value}",),
                                  duration_ms=1000, expected_exit=1)
                self.assertIn("ERROR: EV_ROUTING_RESERVE_SOC", result.log)

    def test_cached_direct_route_still_needs_charging(self):
        options = dict(cache=True, weights="1,0,0,0,0,0,0")
        cold = self.check_trip(**options)
        warm = self.check_trip(saved=cold, **options)
        self.assertEqual(count(cold, (1, 2, 3, 10)), 1)
        self.assertEqual(count(warm, (1, 2, 3, 10)), 2)


class ChargingFailureIsolationTest(ChargingCase):
    def check_pair(self, case, duration, goal, *, seed=1, strict=False, forbidden=False):
        # A genuine restriction or a strict run must stop both vehicles.
        if strict or forbidden:
            proc = self.simulate_case(case, duration, seed=seed)
            log = proc.stdout
            self.assertEqual(proc.returncode, 1, log[-2000:])
            self.assertIn("ERROR: strict routing stopped:" if strict else
                          "ERROR: routing stopped:", log)
            self.assertNotIn("WARNING: isolated charging plan failures:", log)
            with (case / "result" / "routeObservations.csv").open() as stream:
                obs = list(csv.DictReader(stream))
        else:
            obs, log = self.check_run(case, duration, seed=seed)
        ev, car = sorted(obs, key=lambda o: o["vehicle_id"])
        self.assertEqual((ev["vehicle_type"], car["vehicle_type"][:2]), ("8-1", "2-"))
        self.assertEqual((ev["final_goal"], car["final_goal"]), (goal, goal))
        if strict or forbidden:
            self.assertEqual((ev["status"], car["status"]), ("routing_failed", "interrupted"))
            self.assertEqual(ev["recorded_ms"], car["recorded_ms"])
        else:
            self.assertEqual((car["status"], car["actual_exit"]), ("exited", goal))
            if ev["status"] == "routing_failed":
                self.assertLess(int(ev["recorded_ms"]), int(car["recorded_ms"]))
        return ev, log

    def test_committed_fast_station_spur(self):
        # The EV chooses 19 at 1. After accelerating from the 40 km/h
        # approach, it reassesses at 2, already committed to 2 -> 19.
        # Without service, 19 -> 22 ends at a stub, not at destination 10.
        # Seed 131 starts at 65% SoC, with one percentage point to spare.
        for mode in ("default", "logit", "actions", "forbid", "enough",
                     "strict", "allow", "unavailable", "invalid"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                extra = ("CS_SELECTION_RULE=TOP_K_LOGIT", "CS_LOGIT_K=2",
                         "CS_LOGIT_TEMPERATURE=43.28") if mode == "logit" else ()
                write = prepare_case(case, 60, "EV_CHARGING_TRIGGER_SOC=0.65",
                                     "EV_ROUTING_RESERVE_SOC=0.64", "RECEIVE_WAITING_INFO_RATE=1",
                                     "FLAG_OUTPUT_EV_VISITS=true", "RUN_INFO_INTERVAL_MS=60000",
                                     f"FLAG_STRICT_ROUTING={str(mode == 'strict').lower()}",
                                     f"FLAG_COMPARE_CHARGING_ACTIONS={str(mode == 'actions').lower()}",
                                     *extra)
                x = 4050 if mode == "enough" else 4250
                write("network", "0,11,1", "1,1111,0,2", "2,111111,1,10,19", "10,11,2",
                      "19,1111,2,22", "22,11,19")
                write("mapPosition", "0,0,0,0", f"1,{x},0,0", f"2,{x+400},0,0",
                      f"19,{x+500},0,0", f"10,{x+400},-2200,0", f"22,{x+600},0,0")
                write("unsignalizedIntersection", "1", "2", "19")
                write("fixedGenerateTable", "1000,0,10,8-1,0", "3000,0,10,2-0,0")
                write("speedLimit", "0,1,40")
                write("csList", {"forbid": "19,1,45,FORBID", "allow": "19,1,45,ALLOW,0,0",
                                 "unavailable": "19,0,45", "invalid": "19,1,45,FORBID,1,0"}
                      .get(mode, "19,1,45"))
                if mode == "invalid":
                    proc = self.simulate_case(case, 1800000, seed=131)
                    self.assertEqual(proc.returncode, 1)
                    self.assertIn("forbidden passage requires zero metres and seconds", proc.stdout)
                    self.assertNotIn("isolated charging plan failures:", proc.stdout)
                    continue
                ev, log = self.check_pair(case, 1800000, "000010", seed=131,
                                          strict=mode == "strict", forbidden=mode in ("allow", "unavailable"))
                if mode == "unavailable":
                    self.assertIn("no feasible charging plan: vehicle=000000 reason=unavailable", log)
                    continue
                self.assertIn("selected CS Veh: 000000 CS: 000019", log)
                self.assertIn("rejected CS veh 000000 CS 000010 reason=no_route", log)
                if mode == "enough":
                    self.assertEqual((ev["status"], ev["actual_exit"]), ("exited", "000010"))
                    self.assertEqual(log.count("entered CS Veh: 000000"), 1)
                    continue
                self.assertEqual(ev["status"], "routing_failed")
                self.assertIn("CS 000019 first_path=battery_infeasible "
                              "section=000002000019 alternatives=exhausted", log)
                self.assertNotIn("entered CS Veh: 000000", log)
                if mode in ("allow", "strict"):
                    self.assertIn("ERROR: no feasible charging plan: vehicle=000000 reason=no_route", log)
                else:
                    self.assertRegex(log, r"WARNING: no feasible charging plan: vehicle=000000 "
                                     r"reason=battery_infeasible remaining_j=\S+ section=000002000019 ")
                    with (case / "result" / "evVisits.csv").open() as stream:
                        visit, = csv.DictReader(stream)
                    self.assertEqual((visit["state"], visit["cs_id"]), ("unvisited", ""))
                    self.assertGreater(float(visit["recorded_soc"]), .64)

    def test_missed_turn(self):
        # Only the innermost of three lanes can turn towards station 4.
        # Missing 2 -> 5 adds 4 km and invalidates the old charging route.
        for spacing, logit, strict, forbidden in (
                (20, False, False, False), (20, True, False, False),
                (20, False, True, False), (20, False, False, True),
                (45, False, False, False)):
            with self.subTest(spacing=spacing, logit=logit, strict=strict, forbidden=forbidden), \
                    tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                extra = ("CS_SELECTION_RULE=TOP_K_LOGIT", "CS_LOGIT_K=2",
                         "CS_LOGIT_TEMPERATURE=43.28") if logit else ()
                write = prepare_case(case, .5, "FLAG_PROACTIVE_CHARGING=true",
                                     "EV_ROUTING_RESERVE_SOC=0.19", "RECEIVE_WAITING_INFO_RATE=1",
                                     "RUN_INFO_INTERVAL_MS=60000",
                                     f"FLAG_STRICT_ROUTING={str(strict).lower()}", *extra)
                with (case / "vehicleFamily.txt").open("a") as stream:
                    stream.write("2-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0\n")
                write("network", "0,11,1", "1,113311,0,2,9", "9,11,1", "2,331111,1,5,3",
                      "3,1111,2,8", "8,1111,3,5", "5,111111,2,4,8", "4,1111,5,7",
                      "7,1111,4,6", "6,11,7")
                with (case / "init.txt").open("a") as stream:
                    stream.write("FLAG_TRACE_LANE_LOOKAHEAD=true\n")
                x = spacing
                write("mapPosition", "0,-400,0,0", "1,0,0,0", f"2,{x},0,0", f"3,{x+2000},0,0",
                      f"8,{x+2000},-200,0", f"5,{x},-200,0", f"4,{x},-300,0",
                      f"7,{x},-2700,0", f"6,{x},-2800,0", "9,0,300,0")
                (case / "intersection").mkdir()
                write("intersection/000001", "0,105", "200,104", "200,103", "100,1", "101,1", "102,201")
                write("intersection/000002", "0,201", "1,201", "2,201", "2,101", "100,5",
                      "100,201", "200,3", "200,4", "200,5", "200,101")
                write("unsignalizedIntersection", "1", "2", "3", "4", "5", "7", "8")
                write("csList", "4,1,45,ALLOW,0,0")
                write("fixedGenerateTable", "1000,0,6,8-1,0", "3000,0,6,2-1,0")
                write("vehicleRoutingParam", "0,1,0,0,0,1,0,1")
                if forbidden:
                    write("trafficControlSection", "2,3,-,8-1")
                ev, log = self.check_pair(case, 800000, "000006", strict=strict, forbidden=forbidden)
                self.assertIn("selected CS Veh: 000000 CS: 000004", log)
                if forbidden:
                    self.assertIn("no feasible charging plan: vehicle=000000 reason=section", log)
                elif spacing == 45:
                    shifts = re.findall(r"lane_shift event=(\w+) vehicle=000000 section=000001000002", log)
                    self.assertEqual(shifts, ["start", "finish", "start", "finish"])
                    self.assertNotIn("enters intersection while lane changing", log)
                    self.assertEqual((ev["status"], ev["actual_exit"]), ("exited", "000006"))
                    self.assertIn("entered CS Veh: 000000", log)
                else:
                    self.assertEqual(ev["status"], "routing_failed")
                    for cs in ("000004", "000006"):
                        self.assertIn(f"CS {cs} first_path=battery_infeasible "
                                      "section=000002000003 alternatives=exhausted", log)
                    if not strict:
                        self.assertRegex(log, r"WARNING: no feasible charging plan: vehicle=000000 "
                                         r"reason=battery_infeasible remaining_j=\S+ section=000002000003 ")

    def test_last_section(self):
        # Seed 131 starts at 20% with a 19% reserve. Once on 1 -> 10,
        # unvisited station 19 is inaccessible. Only the last 100 m remain.
        for gap, strict, actions, normal in (
                (4500, False, False, True), (4550, False, False, True),
                (4700, False, False, True), (4700, True, False, True),
                (4700, False, True, True), (4700, False, False, False)):
            with self.subTest(gap=gap, strict=strict, actions=actions, normal=normal), \
                    tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 60, "EV_ROUTING_RESERVE_SOC=0.19",
                                     "FLAG_OUTPUT_EV_VISITS=true", "RECEIVE_WAITING_INFO_RATE=1",
                                     "RUN_INFO_INTERVAL_MS=60000",
                                     f"FLAG_STRICT_ROUTING={str(strict).lower()}",
                                     f"FLAG_COMPARE_CHARGING_ACTIONS={str(actions).lower()}")
                write("network", "0,11,1", "1,111111,0,10,19", "10,11,1", "19,1111,1,22", "22,11,19")
                write("mapPosition", "0,0,0,0", f"1,{gap},0,0", f"19,{gap},100,0",
                      f"10,{gap+100},0,0", f"22,{gap},200,0")
                write("unsignalizedIntersection", "1", "19")
                write("fixedGenerateTable", "1000,0,10,8-1,0", "3000,0,10,2-0,0")
                write("csList", "19,1,45", "10,1,5" if normal else "")
                ev, log = self.check_pair(case, 450000, "000010", strict=strict, seed=131)
                self.assertIn("rejected CS veh 000000 CS 000019 reason=no_route", log)
                if gap == 4500:
                    with (case / "result" / "evVisits.csv").open() as stream:
                        visit, = csv.DictReader(stream)
                    self.assertEqual((visit["cs_id"], visit["state"]), ("000010", "charging"))
                    self.assertGreaterEqual(float(visit["entry_soc"]), .19)
                    self.assertEqual(ev["status"], "unfinished")
                else:
                    self.assertEqual(ev["status"], "routing_failed")
                    self.assertIn("rejected CS veh 000000 CS 000010 reason=battery_infeasible", log)
                    if not strict:
                        self.assertRegex(log, r"WARNING: no feasible charging plan: vehicle=000000 "
                                         r"reason=battery_infeasible remaining_j=\S+ section=000001000010 ")


class ChargingAlternativesTest(ChargingCase):
    def test_external_window_at_departure(self):
        # The planned exit fits the first window. With actual service it falls
        # after 196 s. A different external action must not replace the chosen NONE.
        for actions, quantity in ((True, False), (False, True), (False, False)):
            saved = None
            for end in (900000, 196000):
                with self.subTest(actions=actions, quantity=quantity, end=end), \
                        tempfile.TemporaryDirectory() as tmp:
                    case = Path(tmp)
                    write = prepare_case(case, 0.4, "FLAG_USE_EV_EXTERNAL_CS=true",
                                         f"FLAG_COMPARE_CHARGING_ACTIONS={str(actions).lower()}",
                                         f"FLAG_SELECT_CS_QUANTITY={str(quantity).lower()}")
                    station_trip(write)
                    write("vehicleRoutingParam", "1,0,0,0,0,0,0")
                    write("vehicleRoutingPrefRank", "1,1")
                    write("evExternalCS",
                          f"10,3,DEFAULT,0,{end},NONE,OPEN,0,0,0,0,0,100:10:0.02,0:0:0",
                          f"10,3,DEFAULT,{end},1200000,B,OPEN,60,10,0,60,0.4,100:10:0.02,0:0:0")
                    cache = case / "cache" / "route.txt"
                    cache.parent.mkdir()
                    if saved is not None:
                        cache.write_bytes(saved)
                    proc = self.simulate_case(case, 250000, cache=True, read=saved is not None)
                    failed = end == 196000 and (actions or quantity)
                    self.assertEqual(proc.returncode, int(failed), proc.stdout[-1600:])
                    self.assertEqual(proc.stdout.count("entered CS Veh:"), 1)
                    with (case / "result" / "routeObservations.csv").open() as stream:
                        obs, = csv.DictReader(stream)
                    if failed:
                        self.assertEqual((obs["status"], obs["actual_exit"]), ("routing_failed", ""))
                        self.assertIn("first_path=continuation_unavailable section=- alternatives=exhausted",
                                      proc.stdout)
                        self.assertIn("reason=continuation_unavailable remaining_j=1.152e+06", proc.stdout)
                        self.assertEqual(obs["recorded_ms"], departure)
                    else:
                        self.assertEqual(obs["actual_exit"], "000010")
                        trip, = rows(case / "result" / "vehicleTrip.txt")
                        departure = trip[7]
                        saved = cache.read_bytes()
                        self.assertTrue(saved)

    def test_cached_approach_needs_detour(self):
        # Only static weights persist. The shortest route via 2-3 takes
        # too much auxiliary energy at 1 km/h, so use the longer bypass.
        saved = None
        for reuse in (False, True):
            with self.subTest(reuse=reuse), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 0.72)
                two_roads(write, "1,0,0,0,0,0,0", offset=100)
                write("speedLimit", "2,3,1", "2,4,30", "4,5,30", "5,3,30")
                write("fixedGenerateTable", "1000,0,10,8-1,0")
                write("vehicleRoutingPrefRank", "1,1")
                cache = case / "cache" / "route.txt"
                cache.parent.mkdir()
                if reuse:
                    cache.write_bytes(saved)
                (ev,), log = self.check_run(case, 420000, cache=True, read=reuse)
                saved = cache.read_bytes()
                self.assertEqual(count(saved, (1, 2, 3, 10)), 1 + int(reuse))
                self.assertIn("section=000002000003 alternatives=found", log)
                self.assertEqual((ev["status"], ev["actual_exit"]), ("exited", "000010"))
                trip, = rows(case / "result" / "vehicleTrip.txt")
                self.assertTrue(5400 < float(trip[15]) < 5600, trip)

    def test_detour_after_service(self):
        # 3-6 still fits at the last pre-charge check. By departure its
        # predicted entry falls under the limit. Only 3-4-5-6 can finish.
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            write = prepare_case(case, 0.44)
            write("network", "0,11,1", "1,1111,0,2", "2,111111,1,3,21", "21,1111,2,19",
                  "19,1111,21,22", "22,1111,19,3", "3,11111111,2,4,6,22", "4,1111,3,5",
                  "5,1111,4,6", "6,111111,3,5,10", "10,11,6")
            write("mapPosition", "0,0,0,0", "1,1700,0,0", "2,1800,0,0", "21,1800,100,0",
                  "19,1900,100,0", "22,2000,100,0", "3,2000,0,0", "4,2000,-200,0",
                  "5,2600,-200,0", "6,2600,0,0", "10,2700,0,0")
            write("unsignalizedIntersection", "1", "2", "21", "19", "22", "3", "4", "5", "6")
            write("fixedGenerateTable", "1000,0,10,8-1,0")
            write("csList", "19,2,60")
            write("speedLimit", "161300,1200000,3,6,3")
            write("vehicleRoutingParam", "1,0,0,0,0,0,0")
            (obs,), log = self.check_run(case, 300000)
            self.assertEqual((obs["status"], obs["actual_exit"]), ("exited", "000010"))
            self.assertEqual(obs["goal_changes"], "0")
            self.assertEqual(obs["prohibited_entries"], "0")
            self.assertEqual(log.count("entered CS Veh:"), 1)
            trip, = rows(case / "result" / "vehicleTrip.txt")
            self.assertEqual(trip[16], "000019")
            self.assertTrue(3200 < float(trip[15]) < 3300, trip)  # 2.9 km without detour

    def test_two_roads(self):
        # With no stations, only the slower 600 m road fits the EV budget.
        # A conventional vehicle follows through the same fork in both cases.
        for weights in ("0,1,0,0,0,0,0", "1,0,0,0,0,0,0"):
            with self.subTest(weights=weights), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 0.72)
                two_roads(write, weights)
                write("fixedGenerateTable", "1000,0,10,8-1,0", "100000,0,10,2-1,0")
                observations, log = self.check_run(case, 620000)
                ev, = [o for o in observations if o["vehicle_type"] == "8-1"]
                car, = [o for o in observations if o["vehicle_type"] != "8-1"]
                self.assertEqual(len(observations), 2)
                self.assertGreater(int(car["start_ms"]), int(ev["start_ms"]))
                self.assertEqual((ev["status"], ev["actual_exit"]), ("exited", "000010"))
                self.assertEqual(ev["final_goal"], "000010")
                self.assertEqual((car["status"], car["actual_exit"]), ("exited", "000010"))
                if weights.startswith("0,1,"):
                    self.assertIn("CS 000010 first_path=battery_infeasible "
                                  "section=000004000005 alternatives=found", log)
                else:
                    self.assertNotIn("CS 000010 first_path=", log)

    def check_charged_trip(self, case, ev, log, weights, failed_section, distance_limit):
        self.assertEqual((ev["status"], ev["actual_exit"]), ("exited", "000010"))
        if weights.startswith("0,1,"):
            self.assertIn("CS 000019 first_path=battery_infeasible "
                          f"section={failed_section} alternatives=found", log)
        else:
            self.assertNotIn("CS 000019 first_path=", log)
        trip, = rows(case / "result" / "vehicleTrip.txt")
        self.assertEqual(len(trip), 19)
        self.assertEqual(trip[16], "000019")
        self.assertGreater(int(trip[11]), 0)
        self.assertLess(float(trip[15]), distance_limit)

    def test_shared_approach_to_station(self):
        # Both approaches reach 3-6. Only the slower one can cover 6-19.
        for weights in ("0,1,0,0,0,0,0", "1,0,0,0,0,0,0"):
            with self.subTest(weights=weights), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                write = prepare_case(case, 0.78)
                two_roads(write, weights, station=True, shared_approach=True)
                write("fixedGenerateTable", "1000,0,10,8-1,0")
                observations, log = self.check_run(case, 780000)
                ev, = observations
                self.assertEqual(ev["final_goal"], "000010")
                self.assertEqual(ev["goal_changes"], "0")
                self.assertEqual(ev["prohibited_entries"], "0")
                # 6.65 km via 2-3, 7.45 km via 4-5.
                self.check_charged_trip(case, ev, log, weights, "000006000019", 7000)

    def test_two_roads_to_station(self):
        # With 1 kWh the slower approach reaches CS 19 even under time weights.
        # With 0.8 kWh the common section fails before either branch is reached.
        for capacity in (1.0, 0.8):
            for weights in ("0,1,0,0,0,0,0", "1,0,0,0,0,0,0"):
                with self.subTest(kWh=capacity, w=weights), tempfile.TemporaryDirectory() as tmp:
                    case = Path(tmp)
                    write = prepare_case(case, capacity)
                    two_roads(write, weights, station=True)
                    write("fixedGenerateTable", "1000,0,10,8-1,0")
                    observations, log = self.check_run(case, 600000)
                    ev, = observations
                    self.assertEqual(ev["final_goal"], "000010")
                    self.assertEqual(ev["goal_changes"], "0")
                    self.assertEqual(ev["prohibited_entries"], "0")
                    if capacity == 0.8:
                        self.assertEqual(ev["status"], "routing_failed")
                        self.assertIn("first_path=battery_infeasible section=000001000002 "
                                      "alternatives=exhausted", log)
                        self.assertRegex(log, r"WARNING: no feasible charging plan: vehicle=\d+ "
                                         r"reason=battery_infeasible remaining_j=[\d.e+-]+ "
                                         r"section=000001000002")
                        self.assertNotIn("entered CS Veh:", log)
                        continue
                    # 5.5 km via 2-3, 7.1 km via 4-5.
                    self.check_charged_trip(case, ev, log, weights, "000004000005", 6000)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
