"""Run after building advmates-calc and strict-routing-driver in the same directory."""

import re
import sys
import unittest
from collections import namedtuple
from pathlib import Path

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, simulate


STRICT = ("FLAG_STRICT_ROUTING=true",)
TURNS = ("1,10,11,-,2-1", "1,10,21,-,2-1")
SECTIONS = ("10,11,-,2-1", "10,21,-,2-1")
StationCost = namedtuple("StationCost", "total route charge price wait seconds wait_cost")


def strict(exe, **options):
    return simulate(exe, init=STRICT, observe=True, **options)


class StrictRoutingTest(RoutingTestCase):
    def assertStopped(self, result, reason="no_route", start=""):
        stopped, = [o for o in result.observations if o["status"] == "routing_failed"]
        self.assertEqual(stopped["start_ms"], start)
        self.assertEqual(stopped["requested_goal"], "000002")
        self.assertEqual(stopped["final_goal"], "000002")
        self.assertEqual(stopped["actual_exit"], "")
        for key in ("goal_changes", "relaxed_choices", "prohibited_entries"):
            self.assertEqual(stopped[key], "0")
        expected = ["search_failed"] if reason == "no_route" else []
        self.assertEqual(stopped["search_failures"], str(len(expected)))
        self.assertEqual([e["event"] for e in result.events], expected + ["routing_stopped"])
        self.assertTrue(all(e["vehicle_id"] == stopped["vehicle_id"] for e in result.events))
        self.assertEqual(result.events[-1]["reason"], reason)
        self.assertEqual(result.events[-1]["time_ms"], stopped["recorded_ms"])
        self.assertIn("ERROR: strict routing stopped: vehicle=" + stopped["vehicle_id"],
                      result.log)
        self.assertNotRegex(result.log, r"set new goal:|violates traffic regulation")
        if not start:
            self.assertNotIn(stopped["vehicle_id"], [t.vehicle for t in result.trips])
            self.assertNotIn(stopped["vehicle_id"], [p.vehicle for p in result.passages])
        return stopped

    def test_both_branches_blocked(self):
        for turns, sections in ((TURNS, ()), ((), SECTIONS), (TURNS[:1], SECTIONS[1:])):
            with self.subTest(turns=turns):
                result = strict(EXE, turns=turns, sections=sections, expected_exit=1)
                stopped = self.assertStopped(result)
                self.assertEqual(stopped["recorded_ms"], "1000")
                self.assertEqual(result.trips, [])
                self.assertEqual(result.passages, [])

    def test_initial_section_waypoint_and_destination(self):
        for sections, via in (
            (("1,10,-,2-1",), False),
            (("14,13,-,2-1", "22,13,-,2-1"), True),
            (("13,2,-,2-1",), False),
        ):
            with self.subTest(sections=sections):
                vehicle = "1000,1,2,2-1," + ("1,13" if via else "0")
                result = strict(EXE, vehicles=(vehicle,), sections=sections, expected_exit=1)
                stopped = self.assertStopped(result)
                self.assertEqual(stopped["requested_waypoints"], "000013" if via else "")

    def test_legal_paths(self):
        for turns, sections, route in (
            ((), (), DIRECT), (TURNS[1:], (), DIRECT),
            (TURNS[:1], (), DETOUR), ((), SECTIONS[:1], DETOUR),
        ):
            with self.subTest(turns=turns, sections=sections):
                result = strict(EXE, turns=turns, sections=sections)
                self.assertSingleTrip(result[:3], route)
                self.assertEqual(result.events, [])
                self.assertEqual(result.observations[0]["actual_exit"], "000002")
                if not turns and not sections:
                    legacy = simulate(EXE)
                    self.assertEqual(result.trip_bytes, legacy.trip_bytes)
                    self.assertEqual(result.passages, legacy.passages)

    def test_preferred_network_rank(self):
        for kind in ("2-1", "8-1"):
            options = dict(vehicles=(f"1000,1,2,{kind},0",), ev_capacity_kwh=50, duration_ms=3000,
                           routing_params=("1,0,0,0,0,0,0",))
            for rank in ("0", "-1", "1.5", "2147483648"):
                with self.subTest(kind=kind, rank=rank):
                    failed = simulate(EXE, expected_exit=1, preferred_ranks=(f"{rank},1",),
                                      **options)
                    self.assertIn("ERROR: invalid preferred network rank", failed.log)
                    self.assertIn("vehicleRoutingPrefRank.txt", failed.log)
                    self.assertEqual(failed.trips, [])
            for rank in (1, 2147483647):
                with self.subTest(kind=kind, rank=rank):
                    result = strict(EXE, preferred_ranks=(f"{rank},1",), **options)
                    observation, = result.observations
                    self.assertEqual(observation["vehicle_type"], kind)
                    self.assertEqual(observation["status"], "unfinished")
                    self.assertEqual(observation["final_goal"], "000002")
                    self.assertEqual(observation["search_failures"], "0")
                    self.assertEqual(observation["goal_changes"], "0")
                    self.assertEqual(result.events, [])

    def test_cache_restrictions_and_preservation(self):
        saved = simulate(EXE, write_cache=True).cache
        self.assertTrue(saved)
        # Both restrictions are internal to the cached leg, before the goal approach.
        for rules in (dict(turns=TURNS[:1]), dict(sections=SECTIONS[:1])):
            with self.subTest(rules=rules):
                result = strict(EXE, cache_input=saved, cache_probability=1, **rules)
                self.assertSingleTrip(result[:3], DETOUR)
        for cache in (None, saved):
            with self.subTest(existing=bool(cache)):
                failed = strict(EXE, cache_input=cache, cache_probability=1, write_cache=True,
                                sections=SECTIONS, expected_exit=1)
                self.assertStopped(failed)
                self.assertEqual(failed.cache, cache)

    def test_two_vehicles_at_time_limit(self):
        result = strict(EXE, threads=2, duration_ms=16000, turns=TURNS, expected_exit=1,
                        vehicles=("1000,1,2,2-0,0", "16000,1,2,2-1,0"))
        stopped = self.assertStopped(result)
        self.assertEqual(stopped["vehicle_type"], "2-1")
        self.assertEqual(stopped["recorded_ms"], "16000")
        other, = [o for o in result.observations if o["vehicle_type"] == "2-0"]
        self.assertEqual(other["status"], "interrupted")
        trip, = result.trips
        self.assertEqual(trip.vehicle, other["vehicle_id"])
        self.assertIsNone(trip.end_ms)

    def test_batch_without_observation_or_trips(self):
        normal = simulate(EXE, init=STRICT, loops=2, duration_ms=2000)
        self.assertIn("### LOOP: 2/2", normal.log)
        failed = simulate(EXE, init=STRICT, loops=2, trip_output=False, expected_exit=1,
                          vehicles=("1000,1,2,8-1,0",), ev_capacity_kwh=40,
                          sections=("10,11,-,8-1", "10,21,-,8-1"))
        self.assertIsNone(failed.trip_bytes)
        self.assertIsNone(failed.observations)
        self.assertIsNone(failed.events)
        self.assertEqual(failed.passages, [])
        self.assertIn("reason=no_route", failed.log)
        self.assertIn("Simulation failed in loop 1", failed.log)
        self.assertNotIn("### LOOP: 2/2", failed.log)

    def test_local_candidates(self):
        detour = strict(DRIVER, injection="local")
        self.assertIn("STRICT_DRIVER_APPROACH", detour.log)
        self.assertSingleTrip(detour[:3], DETOUR)
        self.assertEqual(detour.events, [])
        blocked = strict(DRIVER, injection="local", expected_exit=1,
                         sections=("10,21,-,2-1", "10,1,-,2-1"))
        self.assertIn("STRICT_DRIVER_APPROACH", blocked.log)
        self.assertStopped(blocked, "no_legal_candidate", start="1000")
        self.assertEqual(blocked.events[-1]["via"], "000010")
        self.assertEqual(blocked.events[-1]["to"], "")

    def test_charging_station_exit(self):
        # The driver requests service at 11 after the vehicle reaches 10→11.
        options = dict(vehicles=("1000,1,2,8-1,1,11",), ev_capacity_kwh=40,
                       stations=("11,1,150",), duration_ms=420000)
        allowed = strict(DRIVER, injection="charge", **options)
        self.assertIn("STRICT_DRIVER_CHARGING", allowed.log)
        self.assertSingleTrip(allowed[:3], DIRECT, "8-1")
        self.assertEqual(allowed.events, [])
        denied = strict(DRIVER, injection="charge_denied", expected_exit=1, **options)
        self.assertIn("STRICT_DRIVER_CHARGING", denied.log)
        self.assertStopped(denied, "section", start="1000")
        self.assertEqual([(p.start, p.end) for p in denied.passages], [(1, 10), (10, 11)])
        event, = denied.events
        self.assertEqual((event["from"], event["via"], event["to"]),
                         ("000010", "000011", "000012"))

    def station_costs(self, strategy=None, routing_params=(), threads=1, step_ms=100):
        injection = {100: "charge_wait", 200: "charge_wait_200ms"}[step_ms]
        settings = STRICT
        if strategy is not None:
            settings += ("RECEIVE_WAITING_INFO_RATE=0", f"CS_SEARCH_STRATEGY_ORDINAL={strategy}")
        result = simulate(
            DRIVER, injection=injection, threads=threads, duration_ms=125000,
            # The first three EVs create the queue at 12. Only the fourth
            # should be free to avoid the station via the other branch.
            vehicles=tuple(f"{t},1,2,8-1,1,12" for t in (1000, 31000, 61000))
                     + ("91000,1,2,8-1,0",),
            stations=("12,2,60",), ev_capacity_kwh=50,
            routing_params=routing_params, init=settings,
        )
        matches = re.findall(
            r"search CS veh 000003 CS (\d+) cost (\S+) \(Route (\S+) ChgTime (\S+)"
            r" Yen (\S+) Wait ([^)]+)\) ChargeSeconds (\S+) WaitCost (\S+)", result.log)
        self.assertCountEqual([row[0] for row in matches], ["000012", "000002"], result.log)
        costs = {}
        for node, *values in matches:
            cost = StationCost(*map(float, values))
            # Allow for rounding each component to six significant digits.
            self.assertAlmostEqual(cost.total, cost.route + cost.charge + cost.price
                                   + cost.wait_cost, delta=0.11)
            if node == "000002":
                self.assertEqual(cost, StationCost(cost.route, cost.route, 0, 0, 0, 0, 0))
            costs[node] = cost
        selected, = re.findall(r"selected CS Veh: 000003 CS: (\d+)", result.log)
        self.assertEqual(costs[selected].total, min(c.total for c in costs.values()))
        # Two 60 kW ports, one FIFO waiter, then the requesting EV. Compare
        # with the measured deficits at the previous step, including approach work.
        values, = re.findall(r"^ENERGY_J (.+)$", result.log, re.MULTILINE)
        first, second, third, own = [
            (0.8 * 50 * 3600000 - float(j)) / 60000 for j in values.split()
        ]
        early, late = sorted((first, second))
        expected_wait = min(early + third, late)
        cost = costs["000012"]
        self.assertGreater(expected_wait, 0)
        self.assertGreater(own, 0)
        self.assertAlmostEqual(cost.seconds, own, delta=0.001)
        if strategy in (None, "WAITING_SUM_COST"):
            self.assertAlmostEqual(cost.wait, expected_wait, delta=0.001)
        else:
            self.assertEqual(cost.wait, 0)
        return cost, selected

    def test_published_station_wait(self):
        # Exercise the default strategy and profiles without a parameter file.
        waits = []
        for threads in (1, 2):
            cost, _ = self.station_costs(threads=threads)
            self.assertEqual((cost.charge, cost.wait_cost), (0, cost.wait))
            waits.append(cost.wait)
        self.assertEqual(waits[0], waits[1])

    def test_legacy_and_explicit_wait_weights(self):
        # The eighth column can disable or amplify waiting independently.
        for service, wait in ((0, None), (0.5, None), (0.5, 0), (0.5, 2), (0, 2)):
            with self.subTest(service=service, wait=wait):
                row = f"0,1,0,0,0,{service},0"
                if wait is not None:
                    row += f",{wait}"
                cost, _ = self.station_costs("WAITING_SUM_COST", (row,))
                self.assertAlmostEqual(cost.charge, cost.seconds * service, delta=0.001)
                self.assertAlmostEqual(cost.wait_cost, cost.wait * (1 if wait is None else wait),
                                       delta=0.001)

    def test_station_time_weights(self):
        weight = 20 / 60
        for strategy in ("COST", "SUM_COST", "WAITING_SUM_COST"):
            with self.subTest(strategy=strategy):
                choices = []
                for ms in (100, 200):
                    row = f"0,1,0,0,0,{weight},0,{weight}"
                    cost, selected = self.station_costs(strategy, (row,), step_ms=ms)
                    choices.append(selected)
                    self.assertAlmostEqual(cost.charge, cost.seconds * weight, delta=0.001)
                    self.assertAlmostEqual(cost.wait_cost, cost.wait * weight, delta=0.001)
                self.assertEqual(choices[0], choices[1])

    def test_moving_vehicle(self):
        for kind, capacity in (("2-1", None), ("8-1", 40)):
            for mode in ("exit", "reroute"):
                with self.subTest(kind=kind, mode=mode):
                    sections = (f"10,21,-,{kind}", f"22,21,-,{kind}") if mode == "reroute" else ()
                    result = strict(DRIVER, injection=mode, threads=2, expected_exit=1,
                                    vehicles=(f"1000,1,2,{kind},0",),
                                    ev_capacity_kwh=capacity, sections=sections)
                    self.assertIn("STRICT_DRIVER_BATCH_RESULT=1", result.log)
                    reason = "no_route" if mode == "reroute" else "section"
                    self.assertStopped(result, reason, start="1000")
                    trip, = result.trips
                    self.assertEqual(trip.recorded_goal, 2)
                    self.assertIsNone(trip.end_ms)
                    self.assertEqual([(p.start, p.end) for p in result.passages], [(1, 10)])
                    event = result.events[-1]
                    if mode == "reroute":
                        self.assertIn("STRICT_DRIVER_REROUTE", result.log)
                        self.assertEqual(event["from"], "000010")
                    else:
                        self.assertIn("STRICT_DRIVER_IN_INTERSECTION", result.log)
                        self.assertEqual((event["from"], event["via"], event["to"]),
                                         ("000001", "000010", "000011"))


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    DRIVER = EXE.with_name("strict-routing-driver" + EXE.suffix)
    unittest.main()
