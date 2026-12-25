"""Run with python3 solver/test/charging_routes.py build/solver/charging-routes-driver."""

import re
import sys
import unittest
from pathlib import Path

from routing_fixture import DETOUR, DIRECT, simulate


class ChargingRoutesTest(unittest.TestCase):
    def test_auxiliary_route_budget(self):
        for rows, watts in (((), 2000), (("default,600",), 600),
                            (("default,600", "8-1,200"), 200),
                            (("8-1,0", "default,600"), 0)):
            with self.subTest(rows=rows):
                result = simulate(DRIVER, duration_ms=500, ev_capacity_kwh=50,
                                  auxiliary=rows, injection=f"aux-{watts}")
                self.assertIn(f"AUX_ROUTE watts={watts}", result.log)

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
