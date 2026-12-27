"""Run with python3 solver/test/route_observation.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, simulate


TURNS = ("1,10,11,-,2-1", "1,10,21,-,2-1")
SECTIONS = ("10,11,-,2-1", "10,21,-,2-1")


class RouteObservationTest(RoutingTestCase):
    def test_output_collision(self):
        with self.assertRaisesRegex(RuntimeError, r"(?s)^solver exit 1\n.*distinct output files"):
            simulate(EXE, observe=True, init=(
                "RESULT_ROUTE_EVENTS_FILE=same.csv",
                "RESULT_VEHICLE_TRIP_FILE=same.csv",
            ))

    def compare_outputs(self, **options):
        original = simulate(EXE, **options)
        self.assertIsNone(original.observations)
        self.assertIsNone(original.events)
        observed = simulate(EXE, observe=True, **options)
        self.assertEqual(observed.trip_bytes, original.trip_bytes)
        self.assertEqual(observed.passages, original.passages)
        self.assertEqual(len(observed.observations), 1)
        summary = observed.observations[0]
        self.assertEqual(summary["vehicle_id"], observed.trips[0].vehicle)
        self.assertEqual(int(summary["final_goal"]), observed.trips[0].recorded_goal)
        self.assertTrue(all(e["vehicle_id"] == summary["vehicle_id"] for e in observed.events))
        return observed, summary

    def test_legal_routes(self):
        for turns, route in (((), DIRECT), (TURNS[:1], DETOUR)):
            with self.subTest(turns=turns):
                result = simulate(EXE, observe=True, turns=turns)
                self.assertSingleTrip((result.trips, result.passages, result.log), route)
                summary, = result.observations
                self.assertEqual(result.events, [])
                self.assertEqual(summary["actual_exit"], "000002")
                self.assertEqual(summary["status"], "exited")
                self.assertEqual(summary["prohibited_entries"], "0")

    def test_relaxed_movement(self):
        for reason, turns, sections in (
            ("turn", TURNS, ()),
            ("section", (), SECTIONS),
            ("turn+section", TURNS, SECTIONS),
        ):
            with self.subTest(reason=reason):
                result, summary = self.compare_outputs(turns=turns, sections=sections)
                self.assertEqual(summary["requested_origin"], "000001")
                self.assertEqual(summary["requested_goal"], "000002")
                self.assertEqual(summary["final_goal"], "000001")
                self.assertEqual(summary["actual_exit"], "000002")
                self.assertEqual(summary["status"], "unintended_exit")
                self.assertEqual(int(summary["recorded_ms"]), result.trips[0].end_ms)
                for key in ("search_failures", "goal_changes", "relaxed_choices",
                            "prohibited_entries"):
                    self.assertEqual(summary[key], "1")
                self.assertEqual([e["event"] for e in result.events], [
                    "search_failed", "goal_changed", "relaxed_choice", "prohibited_entry",
                ])
                failure, change, choice, entry = result.events
                self.assertEqual((failure["from"], failure["to"]), ("000001", "000002"))
                self.assertEqual((change["from"], change["to"]), ("000002", "000001"))
                self.assertEqual(change["reason"], "no_route")
                self.assertEqual(entry["reason"], reason)
                self.assertLess(int(choice["time_ms"]), int(entry["time_ms"]))
                for event in (choice, entry):
                    self.assertEqual((event["from"], event["via"], event["to"]),
                                     ("000001", "000010", "000011"))
                self.assertEqual([(p.start, p.end) for p in result.passages],
                                 list(zip(DIRECT, DIRECT[1:])))

    def test_choice_before_entry_without_legacy_output(self):
        result = simulate(EXE, observe=True, turns=TURNS, trip_output=False, duration_ms=10000)
        self.assertIsNone(result.trip_bytes)
        summary, = result.observations
        self.assertEqual(summary["status"], "unfinished")
        self.assertEqual(summary["actual_exit"], "")
        self.assertEqual(summary["relaxed_choices"], "1")
        self.assertEqual(summary["prohibited_entries"], "0")
        self.assertNotIn("prohibited_entry", [e["event"] for e in result.events])

    def test_vehicle_ids_and_waypoints(self):
        result = simulate(EXE, observe=True, duration_ms=40000, turns=TURNS,
                          vehicles=("1000,1,2,2-1,0", "16000,1,2,2-0,2,12,14"))
        self.assertEqual(len(result.observations), 2)
        by_type = {row["vehicle_type"]: row for row in result.observations}
        self.assertEqual(by_type["2-0"]["requested_waypoints"], "000012|000014")
        self.assertEqual(by_type["2-0"]["prohibited_entries"], "0")
        self.assertEqual(by_type["2-1"]["prohibited_entries"], "1")
        self.assertEqual({event["vehicle_id"] for event in result.events},
                         {by_type["2-1"]["vehicle_id"]})

    def test_waypoint_survives_goal_change(self):
        result = simulate(EXE, observe=True, vehicles=("1000,1,2,2-1,1,13",),
                          sections=("14,13,-,2-1", "22,13,-,2-1"), duration_ms=10000)
        summary, = result.observations
        self.assertEqual(summary["requested_waypoints"], "000013")
        self.assertEqual(summary["requested_goal"], "000002")
        self.assertEqual(summary["goal_changes"], "1")
        self.assertEqual(summary["actual_exit"], "")

    def test_stranded_ev(self):
        # A tiny battery forces depletion before the first intersection.
        ev = dict(vehicles=("1000,1,2,8-1,0",), ev_capacity_kwh=0.0001)
        result, summary = self.compare_outputs(**ev, duration_ms=10000)
        self.assertEqual(summary["status"], "stranded")
        self.assertEqual(summary["actual_exit"], "")
        event, = result.events
        self.assertEqual(event["event"], "stranded")
        self.assertEqual(event["reason"], "battery_depleted")
        self.assertEqual(summary["recorded_ms"], event["time_ms"])
        self.assertLess(int(event["time_ms"]), 10000)
        row = result.trip_bytes.decode().strip().split(",")
        self.assertEqual(len(row), 8)
        self.assertEqual(row[3], "******")
        self.assertEqual(int(row[2]) + int(row[4]), int(event["time_ms"]))
        # No extra simulation step is required to retire a depleted EV.
        for offset in (-100, 0, 100):
            end = int(event["time_ms"]) + offset
            stopped = simulate(EXE, **ev, observe=True, duration_ms=end)
            record, = stopped.observations
            if offset < 0:
                self.assertEqual(record["status"], "unfinished")
                self.assertEqual(stopped.events, [])
            else:
                self.assertEqual(stopped.observations, result.observations)
                self.assertEqual(stopped.events, result.events)
                self.assertEqual(stopped.trip_bytes, result.trip_bytes)

    def test_simultaneous_depletion(self):
        # Two independent approaches, each with less than one step of auxiliary energy.
        result = simulate(
            EXE, vehicles=("1000,1,2,8-1,0", "1000,2,1,8-1,0", "5000,1,2,2-1,0"),
            ev_capacity_kwh=.0001, auxiliary=("8-1,10000",), threads=2,
            observe=True, init=("FLAG_OUTPUT_EV_AUXILIARY=true",), duration_ms=120000)
        self.assertCountEqual([o["status"] for o in result.observations],
                              ["stranded", "stranded", "exited"])
        self.assertEqual(len(result.trips), 3)
        ids = [trip.vehicle for trip in result.trips if trip.end_ms is None]
        self.assertEqual(len(set(ids)), 2)
        summaries = [o for o in result.observations if o["status"] == "stranded"]
        for records in (summaries, result.events, result.auxiliary):
            self.assertCountEqual([r["vehicle_id"] for r in records], ids)
        times = {int(e["time_ms"]) for e in result.events}
        self.assertEqual(len(times), 1)
        self.assertLess(max(times), 5000)
        self.assertTrue(all(e["reason"] == "battery_depleted" for e in result.events))
        self.assertEqual({int(r["recorded_ms"]) for r in summaries + result.auxiliary}, times)

    def test_ev_at_and_before_exit(self):
        # The last detector crossing alone does not prove removal at an OD node.
        for duration, status, exit_id, columns in (
            (90000, "unfinished", "", 8),
            (90100, "exited", "000002", 19),
        ):
            with self.subTest(duration=duration):
                result, summary = self.compare_outputs(
                    vehicles=("1000,1,2,8-1,0",), ev_capacity_kwh=40, duration_ms=duration)
                self.assertEqual(len(result.trip_bytes.split(b",")), columns)
                self.assertEqual(summary["status"], status)
                self.assertEqual(summary["actual_exit"], exit_id)
                self.assertEqual(summary["vehicle_type"], "8-1")
                self.assertEqual(summary["requested_goal"], "000002")
                self.assertEqual(int(summary["recorded_ms"]), duration)
                self.assertEqual(result.events, [])


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
