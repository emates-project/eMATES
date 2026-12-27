"""Run with python3 solver/test/vehicle_restriction.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, run_case


class VehicleRestrictionTest(RoutingTestCase):
    def check_routes(self, expected, **rules):
        vehicles = tuple(f"{1000 + i * 6000},{start},{3 - start},{kind},0"
                         for i, (start, kind) in enumerate(expected))
        trips, passages, log = run_case(EXE, vehicles=vehicles, **rules)
        self.assertCountEqual([(t.origin, t.kind) for t in trips], expected.keys())
        for trip in trips:
            crossings = [p for p in passages if p.vehicle == trip.vehicle]
            route = expected[trip.origin, trip.kind]
            self.assertSingleTrip(([trip], crossings, log), route, trip.kind)
        return log

    def test_invalid_rows_are_diagnosed_and_skipped_in_full(self):
        for key, file, ids, sign_column in (
            ("turns", "trafficControlIntersection.txt", "12,14,13", 4),
            ("sections", "trafficControlSection.txt", "12,14", 3),
        ):
            with self.subTest(file=file):
                rules = (
                    "# comment", "", "12", f"{ids},+", f"{ids},-",
                    f"{ids},x,2-1", f"{ids},-,", f"{ids},-,2-1,99-0",
                    f"{ids},+,2-0,2-1junk", f"{ids},-,2-1,2-0-1",
                    f"{ids},-,2-0 # a valid row after bad ones",
                )
                log = self.check_routes({(1, "2-1"): DIRECT, (1, "2-0"): DETOUR}, **{key: rules})
                warnings = [line for line in log.splitlines()
                            if "WARNING:" in line and f"{file}:" in line]
                self.assertEqual(len(warnings), 8, warnings)
                for number, line in enumerate(warnings, 3):
                    self.assertIn(f"{file}:{number}:", line)
                for line in warnings[:3]:
                    self.assertIn("at least one vehicle type", line)
                self.assertIn(f"expected + or - in column {sign_column}", warnings[3])
                for line in warnings[4:]:
                    self.assertIn("invalid vehicle type", line)

    def test_multi_type_turn_is_directional(self):
        for sign, route in (("-", DETOUR), ("+", DIRECT)):
            with self.subTest(sign=sign):
                rule = (f"12, 14, 13, {sign}, 20, 2-1 # two formats",)
                log = self.check_routes({
                    (1, "2-0"): route, (1, "2-1"): route,
                    (2, "2-0"): DIRECT[::-1], (2, "2-1"): DIRECT[::-1],
                }, turns=rule)
                self.assertNotIn("trafficControlIntersection.txt:", log)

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
