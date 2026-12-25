"""Run with python3 solver/test/cache_approach.py build/solver/advmates-calc."""

import sys
import unittest

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, simulate


VIA_13 = "1000,1,2,2-1,1,13"
VIA_13_14 = "1000,1,2,2-1,2,13,14"
LOOP = (1, 10, 21, 22, 13, 14, 12, 11, 10, 21, 22, 13, 2)


def count(cache, path):
    # Hierarchical cache row: count, type, rank, seven weights, three key
    # intersections, then the path from the start to the goal (inclusive).
    rows = [line.split(",") for line in cache.decode().splitlines()[1:]]
    row, = [row for row in rows if tuple(map(int, row[13:])) == path]
    return int(row[0])


def has_path(cache, path):
    return any(tuple(map(int, row.split(",")[13:])) == path
               for row in cache.decode().splitlines()[1:])


def saved(vehicle, *, cache=None, reuse=1, **rules):
    return simulate(EXE, vehicles=(vehicle,), observe=True, duration_ms=300000,
                    cache_probability=reuse, cache_input=cache, write_cache=True, **rules)


class CacheApproachTest(RoutingTestCase):
    @classmethod
    def setUpClass(cls):
        # Use the router's own file header and keys, including the preferred rank.
        cls.direct = saved(VIA_13).cache
        cls.detour = saved(VIA_13_14).cache
        cls.destination = saved("1000,1,2,2-1,0").cache

    def test_in_memory(self):
        # Both first legs share the same key. With 14 following 13, arriving
        # from 14 is excluded. In reverse order the longer cached leg is legal.
        for first, second, expected in (
            (VIA_13, VIA_13_14, (LOOP, LOOP)),
            (VIA_13_14, VIA_13, (DIRECT, DETOUR)),
        ):
            runs = []
            for reuse, path in enumerate(expected):
                with self.subTest(first=first, reuse=reuse):
                    result = simulate(
                        EXE, vehicles=(first, second.replace("1000,", "16000,", 1)),
                        cache_probability=reuse, duration_ms=300000, observe=True,
                    )
                    self.assertEqual(result.events, [])
                    vehicle, = [s for s in result.observations if s["start_ms"] == "16000"]
                    self.assertEqual(vehicle["actual_exit"], "000002")
                    self.assertEqual(
                        [(p.start, p.end) for p in result.passages
                         if p.vehicle == vehicle["vehicle_id"]], list(zip(path, path[1:])),
                    )
                    runs.append(result)
            if first == VIA_13 and len(runs) == 2:
                self.assertEqual(runs[0].trips, runs[1].trips)
                self.assertEqual(runs[0].passages, runs[1].passages)

    def test_reload_legal_detour(self):
        # A fresh search takes the direct branch. The longer route proves a hit.
        for reuse, path in enumerate((DIRECT, DETOUR)):
            with self.subTest(reuse=reuse):
                result = saved(VIA_13, cache=self.detour, reuse=reuse)
                self.assertSingleTrip((result.trips, result.passages, result.log), path)
                self.assertEqual(count(result.cache, DETOUR[1:-1]), 1 + reuse)

    def test_wait_weight_preserves_legacy_cache(self):
        # Only the station preference changes. A detour proves the old key was reused.
        profile = ("1,0,0,0,0,0,0,2",)
        self.assertEqual(saved(VIA_13_14, routing_params=profile).cache, self.detour)
        result = saved(VIA_13, cache=self.detour, routing_params=profile)
        self.assertSingleTrip((result.trips, result.passages, result.log), DETOUR)
        self.assertEqual(count(result.cache, DETOUR[1:-1]), 2)

    def test_reload_rejected_approach(self):
        for vehicle, path, rules in (
            (VIA_13_14, LOOP, {}),
            (VIA_13, DETOUR, dict(sections=("14,13,-,2-1",))),
            (VIA_13, DETOUR, dict(probabilities=("14,13,0,2-1",))),
        ):
            with self.subTest(vehicle=vehicle, rules=rules):
                result = saved(vehicle, cache=self.direct, **rules)
                self.assertSingleTrip((result.trips, result.passages, result.log), path)
                if rules:
                    self.assertIn("route cache is invalid", result.log)
                    self.assertFalse(has_path(result.cache, DIRECT[1:-1]))
                else:
                    self.assertEqual(count(result.cache, DIRECT[1:-1]), 1)
                self.assertEqual(count(result.cache, DETOUR[1:-1]), 1)

    def test_reload_no_route(self):
        for vehicle, cache, goal, sources, path in (
            (VIA_13, self.direct, 13, (14, 22), DIRECT[1:-1]),
            ("1000,1,2,2-1,0", self.destination, 2, (13,), DIRECT[1:]),
        ):
            for field, value in (("sections", "-"), ("probabilities", "0")):
                with self.subTest(goal=goal, field=field):
                    rules = tuple(f"{i},{goal},{value},2-1" for i in sources)
                    result = saved(vehicle, cache=cache, **{field: rules})
                    self.assertIn(f"search route(from:000001, to:{goal:06d}) failed.", result.log)
                    self.assertEqual(result.events[0]["event"], "search_failed")
                    self.assertIn("route cache is invalid", result.log)
                    self.assertFalse(has_path(result.cache, path))

    def test_reload_intermediate_probability(self):
        for p, cache, path in ((0.5, self.direct, DIRECT), (0.95, self.detour, DETOUR)):
            with self.subTest(probability=p):
                rules = dict(probabilities=(f"14,13,{p},2-1",))
                fresh = saved(VIA_13, reuse=0, **rules)
                result = saved(VIA_13, cache=cache, **rules)
                self.assertEqual(result.events, [])
                self.assertEqual(result.passages, fresh.passages)
                self.assertEqual(result.trip_bytes, fresh.trip_bytes)
                self.assertIn("route cache is invalid", result.log)
                # A stochastic approach is neither reused nor written again.
                self.assertFalse(has_path(result.cache, path[1:-1]))
                self.assertEqual(result.cache, fresh.cache)


if __name__ == "__main__":
    EXE = sys.argv.pop(1)
    unittest.main()
