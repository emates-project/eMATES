"""Run with python3 solver/test/routing_probability.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, run_case


class RoutingProbabilityTest(RoutingTestCase):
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
                self.assertSingleTrip(run_case(EXE, probabilities=probabilities), route)


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
