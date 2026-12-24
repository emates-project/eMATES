"""Run with python3 solver/test/base_rank.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, simulate


# Coming back from 14 requires a second pass through the detour.
VIA_14_DETOUR = (1, 10, 21, 22, 13, 14, 12, 11, 10, 21, 22, 13, 2)


class BaseRankTest(RoutingTestCase):
    def check_route(self, route, *, via_14=True, **rules):
        result = simulate(
            EXE, vehicles=("1000,1,2,2-1,1,14" if via_14 else "1000,1,2,2-1,0",),
            duration_ms=300000 if via_14 else 180000, observe=True, **rules,
        )
        self.assertSingleTrip((result.trips, result.passages, result.log), route)
        summary, = result.observations
        self.assertEqual(summary["vehicle_id"], result.trips[0].vehicle)
        self.assertEqual(summary["requested_waypoints"], "000014" if via_14 else "")
        self.assertEqual(summary["requested_goal"], "000002")
        self.assertEqual(summary["actual_exit"], "000002")
        self.assertEqual(summary["status"], "exited")
        self.assertEqual(summary["prohibited_entries"], "0")
        self.assertEqual(result.events, [])

    def test_waypoint(self):
        for name, rules, route in (
            ("unrestricted", {}, DIRECT),
            ("turn at fork", dict(turns=("1,10,11,-,2-1",)), VIA_14_DETOUR),
            ("internal turn", dict(turns=("10,11,12,-,2-1",)), VIA_14_DETOUR),
            ("section", dict(sections=("11,12,-,2-1",)), VIA_14_DETOUR),
            ("zero", dict(probabilities=("11,12,0,2-1",)), VIA_14_DETOUR),
            ("one", dict(probabilities=("11,12,1,2-1",)), DIRECT),
        ):
            with self.subTest(case=name):
                self.check_route(route, **rules)

    def test_without_waypoint(self):
        for rules in (dict(sections=("11,12,-,2-1",)), dict(probabilities=("11,12,0,2-1",))):
            with self.subTest(rules=rules):
                self.check_route(DETOUR, via_14=False, **rules)


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
