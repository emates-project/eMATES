"""Run with python3 solver/test/routing_probability.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, run_case


class RoutingProbabilityTest(unittest.TestCase):
    def test_serial_sections(self):
        for name, probabilities, route in (
            ("unrestricted", (), DIRECT),
            ("both one", ("11,12,1,2-1", "12,14,1,2-1"), DIRECT),
            ("other model", ("11,12,0,2-0", "12,14,1,2-1"), DIRECT),
            ("single zero", ("11,12,0,2-1",), DETOUR),
            ("zero then one", ("11,12,0,2-1", "12,14,1,2-1"), DETOUR),
            ("one then zero", ("11,12,1,2-1", "12,14,0,2-1"), DETOUR),
        ):
            with self.subTest(case=name):
                trips, passages, log = run_case(EXE, probabilities=probabilities)
                self.assertEqual(len(trips), 1)
                trip = trips[0]
                self.assertEqual(trip.kind, "2-1")
                self.assertEqual((trip.origin, trip.recorded_goal), (1, 2))
                self.assertIsNotNone(trip.end_ms)
                self.assertNotRegex(
                    log, r"search route\(from:.*failed|set new goal:|violates traffic regulation"
                )
                # Check every directed section, including the approach to the goal.
                self.assertEqual(
                    [(p.vehicle, p.start, p.end) for p in passages],
                    [(trip.vehicle, a, b) for a, b in zip(route, route[1:])],
                )
                self.assertLessEqual(passages[-1].time_ms, trip.end_ms)


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
