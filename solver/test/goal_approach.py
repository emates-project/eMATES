"""Run with python3 solver/test/goal_approach.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, simulate


class GoalApproachTest(RoutingTestCase):
    def drive(self, waypoints, **rules):
        gates = ",".join(str(i) for i in (len(waypoints), *waypoints))
        result = simulate(EXE, vehicles=(f"1000,1,2,2-1,{gates}",), observe=True,
                          duration_ms=300000 if len(waypoints) > 1 else 180000, **rules)
        summary, = result.observations
        self.assertEqual(summary["requested_waypoints"], "|".join(f"{i:06d}" for i in waypoints))
        self.assertEqual(summary["requested_goal"], "000002")
        return result

    def test_legal_approach(self):
        for name, via, rules, route in (
            ("no waypoint", (), dict(sections=("14,13,-,2-1",)), DETOUR),
            ("upstream", (13,), dict(sections=("10,11,-,2-1",)), DETOUR),
            ("denied", (13,), dict(sections=("14,13,-,2-1",)), DETOUR),
            ("zero", (13,), dict(probabilities=("14,13,0,2-1",)), DETOUR),
            ("unrestricted", (13,), {}, DIRECT),
            ("other approach", (13,), dict(sections=("22,13,-,2-1",)), DIRECT),
            ("other model", (13,), dict(sections=("14,13,-,2-0",)), DIRECT),
            ("reverse", (13,), dict(probabilities=("13,14,0,2-1",)), DIRECT),
            ("one", (13,), dict(probabilities=("14,13,1,2-1", "13,2,1,2-1")), DIRECT),
            ("revisit", (14, 13, 14), {},
             (1, 10, 11, 12, 14, 13, 22, 21, 10, 11, 12, 14, 13, 2)),
        ):
            with self.subTest(case=name):
                result = self.drive(via, **rules)
                self.assertSingleTrip((result.trips, result.passages, result.log), route)
                self.assertEqual(result.observations[0]["actual_exit"], "000002")
                self.assertEqual(result.events, [])

    def test_intermediate_probability(self):
        # Either branch is legal, but sampling the approach must not strand
        # the vehicle at 13 since the alternative branch is always available.
        for p in (0.5, 0.95):
            with self.subTest(probability=p):
                result = self.drive((13,), probabilities=(f"14,13,{p},2-1",))
                route = (1,) + tuple(passage.end for passage in result.passages)
                self.assertIn(route, (DIRECT, DETOUR))
                self.assertSingleTrip((result.trips, result.passages, result.log), route)
                self.assertEqual(result.events, [])

    def test_no_eligible_approach(self):
        # The vehicle may subsequently change its goal. Check the failed leg
        # separately since the event records the requested final destination.
        for via, goal, sources in (((13,), 13, (14, 22)), ((), 2, (13,))):
            for field, value, reason in (("sections", "-", "restriction"),
                                         ("probabilities", "0", "probability")):
                with self.subTest(goal=goal, field=field):
                    rules = tuple(f"{i},{goal},{value},2-1" for i in sources)
                    result = self.drive(via, **{field: rules})
                    self.assertIn(f"search route(from:000001, to:{goal:06d}) failed.", result.log)
                    self.assertEqual(result.events[0]["event"], "search_failed")
                    self.assertGreaterEqual(int(result.observations[0]["search_failures"]), 1)
                    for i in sources:
                        self.assertIn(
                            f"rejected approach {i:06d}->{goal:06d} type=2-1 ({reason})",
                            result.log,
                        )
                    if field == "probabilities":
                        self.assertEqual(result.observations[0]["prohibited_entries"], "0")


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
