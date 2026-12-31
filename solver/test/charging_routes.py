"""Run with python3 solver/test/charging_routes.py build/solver/charging-routes-driver."""

import re
import sys
import unittest
from pathlib import Path

from routing_fixture import DETOUR, DIRECT, simulate


class ChargingRoutesTest(unittest.TestCase):
    def test_invalid_external_profiles(self):
        flags = ("FLAG_USE_EV_EXTERNAL_CS=true",)
        row = "2,13,DEFAULT,0,86400000,A,OPEN,60,50,10,3600,40,500:40:1,500:40:1"
        for profiles in ((), (row, row), (row.replace("2,13,", "2,10,"),),
                         (row.replace("60,50,", "60,-1,"),), (row + ",",),
                         (row.replace("500:40:1", "500:40:nan"),),
                         (row.replace("86400000", "0"),)):
            result = simulate(DRIVER, duration_ms=500, init=flags, monitor=False,
                              external=profiles, expected_exit=1, injection="output")
            self.assertIn("evExternalCS.txt:", result.log)
        result = simulate(DRIVER, duration_ms=500, monitor=False, external=(row,),
                          init=flags + ("RESULT_EV_EXTERNAL_CS_FILE=./evExternalCS.txt",),
                          expected_exit=1, injection="output")
        self.assertIn("RESULT_EV_EXTERNAL_CS_FILE requires a distinct file", result.log)

    def test_external_continuations(self):
        result = simulate(
            DRIVER, duration_ms=5000, observe=True, monitor=False, ev_capacity_kwh=50,
            stations=("12,2,60", "21,2,60"), vehicles=("1000,1,2,8-1,1,13",),
            init=("FLAG_USE_EV_EXTERNAL_CS=true", "RECEIVE_WAITING_INFO_RATE=0"),
            routing_params=("1,0,0,0,0,0,0",), injection="external",
            external=("2,13,DEFAULT,10000,86400000,A,OPEN,60,50,10,3600,40,500:40:1,500:40:1",
                      "2,13,DEFAULT,10000,86400000,NONE,OPEN,0,0,0,0,40,500:40:1,0:0:0"))
        self.assertEqual(re.findall(r"EXTERNAL_TRIAL (\d+)", result.log),
                         ["000012", "000021", "000002"])
        summary, = result.observations
        self.assertEqual(summary["requested_waypoints"], "000013")
        self.assertEqual(summary["status"], "unfinished")

    def test_observed_energy_cache(self):
        options = dict(duration_ms=500, ev_capacity_kwh=50, injection="energy-cache",
                       stations=("11,2,60,ALLOW,7,13", "12,2,60,ALLOW,30,45"),
                       sections=("10,21,-,8-1",), cache_probability=1, write_cache=True,
                       init=("FLAG_USE_EV_LINK_ENERGY=true",))
        fresh = simulate(DRIVER, **options)
        self.assertTrue(fresh.cache)
        cached = simulate(DRIVER, cache_input=fresh.cache, **options)
        for result, searches in ((fresh, 1), (cached, 0)):
            self.assertIn(f"OD_CACHE searches={searches} ", result.log)
            self.assertIn("CACHE_ENERGY demand_j=65000 samples=3", result.log)

    def test_observed_energy_threshold(self):
        for invalid in ("0", "-1", "2.5", "nan", "999999999999", "12cars"):
            result = simulate(DRIVER, init=(f"EV_LINK_ENERGY_MIN_SAMPLES={invalid}",),
                              injection="output", expected_exit=1)
            self.assertIn("EV_LINK_ENERGY_MIN_SAMPLES", result.log)

    def test_energy_followers(self):
        # A cold start, sparse and dense histories, then an empty window before the last EV.
        starts = (1000, 151000, 156000, 161000, 301000, 306000, 601000)
        options = dict(duration_ms=750000, ev_capacity_kwh=50, injection="energy-followers", monitor=False,
                       sections=("10,21,-,8-1",), routing_params=("1,0,0,0,0,0,0",),
                       vehicles=tuple(f"{t},1,2,8-1,0" for t in starts))
        baseline = None
        for mode, flags, counts in (("physical", (), [0] * len(starts)),
                                    ("observed", ("FLAG_USE_EV_LINK_ENERGY=true",),
                                     [0, 1, 1, 1, 3, 3, 0])):
            run = simulate(DRIVER, init=("INTERVAL_RENEW_LINK_FLOW=150", *flags), **options)
            rows = re.findall(r"FOLLOWER \d+ samples=(\d+) predicted_wh=(\S+) actual_wh=(\S+)", run.log)
            self.assertEqual([int(n) for n, _, _ in rows], counts, rows)
            self.assertEqual(len(run.trips), len(starts))
            self.assertTrue(all(t.end_ms for t in run.trips))
            actual = [float(a) for _, _, a in rows]
            predicted = [float(p) for _, p, _ in rows]
            if baseline:
                self.assertEqual(actual, baseline[0])
                self.assertEqual(predicted[0], baseline[1][0])
                self.assertNotEqual(predicted[-2], baseline[1][-2])
                self.assertEqual(predicted[-1], baseline[1][-1])
            else:
                baseline = actual, predicted
            for group, skip in (("all", 0), ("later", 1)):
                errors = [p - a for p, a in zip(predicted[skip:], actual[skip:])]
                mae = sum(map(abs, errors)) / len(errors)
                under = sum(e < 0 for e in errors) / len(errors)
                print(f"EV forecast {mode} {group} n={len(errors)} MAE={mae:.6f} Wh "
                      f"underprediction={under:.2%}")

    def test_stranded_lane_cleanup(self):
        result = simulate(DRIVER, duration_ms=5000, ev_capacity_kwh=50, observe=True,
                          vehicles=("1000,1,2,8-1,0",), injection="stranded", trip_output=False)
        self.assertIsNone(result.trip_bytes)
        summary, = result.observations
        event, = result.events
        self.assertEqual((summary["status"], summary["recorded_ms"]), ("stranded", "2000"))
        self.assertEqual((event["event"], event["time_ms"]), ("stranded", "2000"))

    def test_auxiliary_route_budget(self):
        demand = {}
        for rows, watts in (((), 2000), (("default,600",), 600),
                            (("default,600", "8-1,200"), 200),
                            (("8-1,0", "default,600"), 0),
                            (("8-1,1000",), 1000), (("8-1,200,0",), 200),
                            (("8-1,200,800",), 1000),
                            (("8-1,200,1800",), 2000)):
            with self.subTest(rows=rows):
                result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                                  auxiliary=rows, injection=f"aux-{watts}")
                match = re.search(rf"AUX_ROUTE watts={watts} demand_j=(\S+)", result.log)
                self.assertIsNotNone(match)
                value = float(match.group(1))
                if watts in demand:
                    self.assertEqual(value, demand[watts])
                demand[watts] = value

    def test_drivetrain_route_budget(self):
        # At 36 km/h the probe must interpolate both speed and wheel power
        # for the driving step, the two sections and the intervening junction.
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                          drivetrain=("8-1,DRIVE,72,4,0,0.9,synthetic",
                                      "8-1,DRIVE,0,0,0,0.4,synthetic",
                                      "8-1,DRIVE,72,0,0,0.7,synthetic",
                                      "8-1,DRIVE,0,4,0,0.6,synthetic",
                                      "8-1,REGEN,0,0,0,0.5,synthetic-regen",
                                      "8-1,LIMIT,0,0,0,0,synthetic-limit"),
                          injection="drivetrain")
        self.assertIn("AUX_ROUTE watts=2000", result.log)

    def test_usable_capacity_route_reserve(self):
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=60,
                          battery=("8-1,54",), init=("EV_ROUTING_RESERVE_SOC=0.1",),
                          injection="usable")
        self.assertIn("AUX_ROUTE watts=2000", result.log)

    def test_usable_capacity_trip_output(self):
        options = dict(injection="output", vehicles=("1000,1,2,8-1,0",), monitor=False)
        configured = simulate(DRIVER, ev_capacity_kwh=60, battery=("8-1,54",), **options)
        legacy = simulate(DRIVER, ev_capacity_kwh=54, **options)
        full = simulate(DRIVER, ev_capacity_kwh=60, **options)
        trip, = configured.trips
        self.assertIsNotNone(trip.end_ms)
        self.assertEqual(configured.trip_bytes, legacy.trip_bytes)
        # The same journey consumes a larger fraction of 54 kWh than of 60 kWh.
        self.assertLess(float(configured.trip_bytes.split(b",")[17]),
                        float(full.trip_bytes.split(b",")[17]))

    def test_auxiliary_output(self):
        options = dict(injection="output", vehicles=("1000,1,2,8-1,0",), ev_capacity_kwh=50,
                       monitor=False)
        legacy = simulate(DRIVER, **options)
        self.assertIsNone(legacy.auxiliary)
        trip, = legacy.trips
        self.assertIsNotNone(trip.end_ms)
        # One uninterrupted road trip, no station time. The exit step removes
        # the vehicle before it can consume another step of auxiliary energy.
        elapsed_ms = trip.end_ms - int(legacy.trip_bytes.split(b",")[2])
        for rows, mode, base, hvac in (((), "combined", 2000, 0),
                                      (("8-1,200,1800",), "split", 200, 1800)):
            with self.subTest(mode=mode):
                result = simulate(DRIVER, **options, auxiliary=rows,
                                  init=("FLAG_OUTPUT_EV_AUXILIARY=true",))
                self.assertEqual(result.trip_bytes, legacy.trip_bytes)
                self.assertIsNone(result.observations)
                row, = result.auxiliary
                self.assertEqual(list(row), [
                    "vehicle_id", "vehicle_type", "recorded_ms", "mode", "base_J",
                    "hvac_J", "total_J", "stopped_base_J", "stopped_hvac_J"])
                self.assertEqual((row["vehicle_id"], row["vehicle_type"], row["mode"]),
                                 (trip.vehicle, "8-1", mode))
                self.assertEqual(int(row["recorded_ms"]), trip.end_ms)
                self.assertEqual(float(row["base_J"]), elapsed_ms * base / 1000)
                self.assertEqual(float(row["hvac_J"]), elapsed_ms * hvac / 1000)
                self.assertEqual(float(row["total_J"]), elapsed_ms * (base + hvac) / 1000)
                stopped = float(row["stopped_base_J"])
                self.assertTrue(0 <= stopped <= float(row["base_J"]))
                self.assertEqual(float(row["stopped_hvac_J"]) * base, stopped * hvac)

    def test_active_ev_auxiliary_with_route_observations(self):
        result = simulate(DRIVER, injection="output", duration_ms=20000, ev_capacity_kwh=50,
                          vehicles=("1000,1,2,8-1,0", "16000,1,2,2-1,0"),
                          auxiliary=("8-1,200,800",), init=("FLAG_OUTPUT_EV_AUXILIARY=true",),
                          observe=True, trip_output=False)
        self.assertIsNone(result.trip_bytes)
        by_type = {r["vehicle_type"]: r for r in result.observations}
        self.assertEqual(set(by_type), {"2-1", "8-1"})
        self.assertEqual(by_type["8-1"]["status"], "unfinished")
        row, = result.auxiliary
        for field in ("vehicle_id", "vehicle_type", "recorded_ms"):
            self.assertEqual(row[field], by_type["8-1"][field])
        self.assertEqual(row["mode"], "split")
        base = float(row["base_J"])
        self.assertGreater(base, 0)
        self.assertEqual(float(row["hvac_J"]), 4 * base)
        self.assertEqual(float(row["total_J"]), 5 * base)

    def test_auxiliary_output_conflict(self):
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                          auxiliary=("default,200,800",), expected_exit=1,
                          init=("FLAG_OUTPUT_EV_AUXILIARY=true",
                                "EV_AUXILIARY_FILE=evAuxiliary.txt",
                                "RESULT_EV_AUXILIARY_FILE=evAuxiliary.txt"))
        self.assertIn("distinct file from EV_AUXILIARY_FILE", result.log)
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                          drivetrain=("8-1,DRIVE,0,0,0,0.9,synthetic",), expected_exit=1,
                          init=("FLAG_OUTPUT_EV_AUXILIARY=true",
                                "EV_DRIVETRAIN_FILE=evDrivetrain.txt",
                                "RESULT_EV_AUXILIARY_FILE=evDrivetrain.txt"))
        self.assertIn("distinct file from EV_DRIVETRAIN_FILE", result.log)
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50, expected_exit=1,
                          init=("FLAG_OUTPUT_EV_AUXILIARY=true",
                                "EV_CHARGING_CURVE_FILE=chargingCurve.txt",
                                "RESULT_EV_AUXILIARY_FILE=chargingCurve.txt"))
        self.assertIn("distinct file from EV_CHARGING_CURVE_FILE", result.log)

    def test_invalid_auxiliary_file(self):
        result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                          auxiliary=("default,600", "8-1,-1"), expected_exit=1)
        self.assertRegex(result.log, r"ERROR: .+evAuxiliary\.txt:2:")

    def trials(self, mode, **rules):
        # End on the first section. Only the proposals should visit 12 or 21.
        result = simulate(
            DRIVER, duration_ms=5000, observe=True, ev_capacity_kwh=50,
            stations=("21,2,60",) if mode == "no_direct" else ("12,2,60", "21,2,60"),
            vehicles=("1000,1,2,8-1,0" if mode == "no_direct" else "1000,1,2,8-1,1,13",),
            init=("FLAG_STRICT_ROUTING=true", "RECEIVE_WAITING_INFO_RATE=0"),
            routing_params=("1,0,0,0,0,0,0",), injection=mode, **rules,
        )
        rows = re.findall(r"CS_TRIAL (\d+) status=\d+ keep=\d+ path=([\d,]*)", result.log)
        targets = [21, 2] if mode == "no_direct" else [12, 21, 2]
        self.assertEqual([int(target) for target, _ in rows], targets, result.log)
        summary, = result.observations
        self.assertEqual(summary["requested_waypoints"], "000013")
        self.assertEqual(summary["status"], "unfinished")
        self.assertEqual(summary["requested_goal"], "000002")
        self.assertEqual(summary["final_goal"], "000002")
        self.assertEqual(summary["search_failures"], "0")
        self.assertEqual(summary["goal_changes"], "0")
        self.assertEqual(result.events, [])
        return {int(target): tuple(int(i) for i in path.split(",") if i)
                for target, path in rows}

    def test_cost_by_approach_and_cached_route(self):
        # At 13, the prefix via 22 is cheaper until its long terminal
        # section is added. The straight approach via 14 should win.
        options = dict(duration_ms=5000, ev_capacity_kwh=50,
                       vehicles=("1000,1,2,8-1,1,13",), injection="costs",
                       branch=("21,100,160,0", "22,240,160,0"),
                       write_cache=True, cache_probability=1)
        cold = simulate(DRIVER, **options)
        self.assertTrue(cold.cache)
        simulate(DRIVER, cache_input=cold.cache, **options)

    def test_cache_cost_and_exact_profile(self):
        def run(profile, searches, saved=None, via=False):
            result = simulate(
                DRIVER, duration_ms=500, ev_capacity_kwh=50,
                stations=("11,2,60,ALLOW,7,13", "12,2,60,ALLOW,30,45"),
                sections=("10,21,-,8-1",), routing_params=(profile,),
                injection="cache-via" if via else "cache",
                cache_probability=1, write_cache=True, cache_input=saved,
            )
            self.assertIn(f"OD_CACHE searches={searches} ", result.log)
            return result.cache

        for profile, via in (("1,0,10,0,0,0,0", False), ("1,0,10,0,0,0,0", True),
                             ("0,0,0,0,0,0,0", True)):
            with self.subTest(profile=profile, via=via):
                saved = run(profile, 3 if via else 1, via=via)
                run(profile, 0, saved, via)

        # The old six-digit output rounded the first weight to the second.
        precise = "0.123456789,0,0,0,0,0,0"
        saved = run(precise, 1)
        run(precise, 0, saved)
        run("0.123457,0,0,0,0,0,0", 1, saved)

    def check_passages(self, mode, stations, bypass=False):
        options = dict(duration_ms=5000, ev_capacity_kwh=50, stations=stations,
                       vehicles=("1000,1,2,8-1,1,13",), injection=mode,
                       sections=() if bypass else ("10,21,-,8-1",),
                       write_cache=True, cache_probability=1)
        cold = simulate(DRIVER, **options)
        self.assertTrue(cold.cache)
        warm = simulate(DRIVER, cache_input=cold.cache, **options)
        for run in (cold, warm):
            self.assertIn(f"CS_PASSAGES {len(stations)}", run.log)

    def test_station_passages_and_service_on_the_same_path(self):
        # Legacy, AUTO and explicit zero fees still count unserved passages.
        for stations in ((), ("12,2,60",), ("11,2,60", "12,2,60"),
                         ("11,2,60,AUTO", "12,2,60,ALLOW,0,0")):
            with self.subTest(stations=stations):
                self.check_passages("passages", stations)
        # Different offsets make it possible to detect exemption of the wrong stop.
        self.check_passages("weighted", ("11,2,60,ALLOW,7,13", "12,2,60,ALLOW,30,45"))

    def test_bypass_and_service_at_restricted_station(self):
        # A high price permits a mandatory crossing. A ban rejects it.
        for mode, row in (("expensive", "12,2,60,ALLOW,3000,1000"),
                          ("forbidden", "12,2,60,FORBID")):
            with self.subTest(mode=mode):
                self.check_passages(mode, (row,), bypass=True)

    def test_both_stations_and_direct_keep_waypoint(self):
        paths = self.trials("open")
        self.assertEqual(paths[12], DIRECT)
        self.assertEqual(paths[21], DETOUR)
        self.assertIn(paths[2], (DIRECT, DETOUR))

    def test_only_station_b_unreachable(self):
        # Both incoming directions must be blocked to rule out a visit via 13.
        for rules in (dict(sections=("10,21,-,8-1", "22,21,-,8-1")),
                      dict(probabilities=("10,21,0,8-1", "22,21,0,8-1"))):
            with self.subTest(rules=rules):
                paths = self.trials("no_b", **rules)
                self.assertEqual(paths[12], DIRECT)
                self.assertEqual(paths[2], DIRECT)

    def test_all_trials_fail_on_last_leg_after_departure(self):
        self.trials("blocked")

    def test_only_direct_trial_fails(self):
        paths = self.trials("no_direct", turns=("14,13,2,-,8-1", "14,13,22,-,8-1"))
        self.assertEqual(paths[21], DETOUR)
        self.assertEqual(paths[2], ())

    def test_invalid_rank_does_not_commit_or_draw(self):
        self.trials("bad_rank")


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
