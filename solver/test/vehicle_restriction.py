"""Run with python3 solver/test/vehicle_restriction.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, run_case


class VehicleRestrictionTest(RoutingTestCase):
    def test_serial_sections(self):
        disjoint = ("11,12,+,2-1", "12,14,+,2-0")
        overlap = ("11,12,+,2-0,2-1", "12,14,+,2-1")
        for name, sections, kind, route in (
            ("unrestricted", (), "2-1", DIRECT),
            ("single allow", ("12,14,+,2-0",), "2-1", DETOUR),
            ("disjoint", disjoint, "2-1", DETOUR),
            ("disjoint", disjoint, "2-0", DETOUR),
            ("in both", overlap, "2-1", DIRECT),
            ("in first only", overlap, "2-0", DETOUR),
            ("allow then deny", ("11,12,+,2-1", "12,14,-,2-1"), "2-1", DETOUR),
            ("same section", ("11,12,+,2-1", "11,12,-,2-1"), "2-1", DIRECT),
            ("opposite direction", ("11,12,+,2-1", "14,12,-,2-1"), "2-1", DIRECT),
        ):
            with self.subTest(case=name, kind=kind):
                result = run_case(EXE, vehicles=(f"1000,1,2,{kind},0",), sections=sections)
                self.assertSingleTrip(result, route, kind)

    def test_serial_turns_and_sections(self):
        for name, sections, turns, route in (
            ("single turn", (), ("12,14,13,-,2-1",), DETOUR),
            ("disjoint turns", (), ("10,11,12,+,2-1", "12,14,13,+,2-0"), DETOUR),
            ("section allows", ("11,12,+,2-1",), ("12,14,13,-,2-1",), DETOUR),
            ("turn allows", ("12,14,-,2-1",), ("10,11,12,+,2-1",), DETOUR),
            ("both allow", ("11,12,+,2-1",), ("12,14,13,+,2-1",), DIRECT),
        ):
            with self.subTest(case=name):
                result = run_case(EXE, sections=sections, turns=turns)
                self.assertSingleTrip(result, route)


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
