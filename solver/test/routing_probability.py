"""Run with python3 solver/test/routing_probability.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, run_case


class RoutingProbabilityTest(RoutingTestCase):
    def test_invalid_rows_do_not_claim_any_type(self):
        bad = ("-0.1", "1.01", "nan", "inf", "-inf", "0.5x", "0. 5",
               "1e999", "-1e-999", "", "abc")
        rules = (
            "# comment", "",
            *(f"11,12,{p},2-0,2-1" for p in bad),
            "11,12,0", "11,12,0,2-0,2-1,", "11,12,0,2-0,2-1,99-1",
            "11,12,1,20,2-1 # valid row after invalid rows",
        )
        for kind in ("2-0", "2-1"):
            with self.subTest(kind=kind):
                result = run_case(EXE, probabilities=rules, vehicles=(f"1000,1,2,{kind},0",))
                self.assertSingleTrip(result, DIRECT, kind)
                warnings = [line for line in result[2].splitlines()
                            if "WARNING:" in line and "vehicleRoutingProbability.txt:" in line]
                self.assertEqual(len(warnings), len(bad) + 3, warnings)
                for number, line in enumerate(warnings, 3):
                    self.assertIn(f"vehicleRoutingProbability.txt:{number}:", line)
                for line in warnings[:len(bad)]:
                    self.assertIn("finite routing probability in [0,1]", line)
                self.assertIn("at least one vehicle type", warnings[-3])
                for line in warnings[-2:]:
                    self.assertIn("invalid vehicle type", line)
                self.assertNotIn("already added to routing probability", result[2])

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
