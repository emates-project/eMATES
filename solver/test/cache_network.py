"""Check static network compatibility before importing persisted route rows."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from cache_approach import count


DIRECT = (10, 11, 13, 2)
DETOUR = (10, 12, 13, 2)


def run_case(saved=None, *, moved=False, cross=False, wider=False, rules=(), turns=(),
             probabilities=(), complete=False, reverse=False):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)

        def write(name, *rows):
            (case / (name + ".txt")).write_text("\n".join(rows) + "\n")

        branches = ("11,1111,10,13", "12,1111,13,10")
        if cross:
            # Connect 11 to 12 without changing any IDs or coordinates.
            branches = ("11,111111,10,13,12", "12,111111,13,10,11")
        network = ("1,11,10", "2,11,13", "10,111111,1,11,12", *branches, "13,111111,11,2,12")
        if wider:
            network = tuple(",".join([node, lanes.replace("1", "2"), *links])
                            for node, lanes, *links in (row.split(",") for row in network))
        write("network", *(network[::-1] if reverse else network))
        a, b = (300, -100) if moved else (100, -300)
        write("mapPosition", "1,-300,0,0", "2,500,0,0", "10,0,0,0",
              f"11,100,{a},0", f"12,100,{b},0", "13,200,0,0")
        write("unsignalizedIntersection", "10", "11", "12", "13")
        write("init", "NUM_THREAD=1")
        write("vehicleRoutingParam", "1,0,0,0,0,0,0")
        write("fixedGenerateTable", "1000,1,2,20,0")
        if rules:
            write("trafficControlSection", *rules)
        if turns:
            write("trafficControlIntersection", *turns)
        if probabilities:
            write("vehicleRoutingProbability", *probabilities)
        cache = case / "cache" / "route.txt"
        cache.parent.mkdir()
        if saved is not None:
            cache.write_bytes(saved)
        result = subprocess.run(
            [EXE, "-d", tmp + "/", "-r", "5", "-t", "120000" if complete else "3000",
             "-s", "-m", "-L", "--no-generate-random-vehicle", "--cache-routing-write",
             "--cache-routing-read" if saved is not None else "--no-cache-routing-read",
             "--cache-routing-probability", "1"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=75,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if result.returncode or not cache.exists():
            raise AssertionError(result.stdout[-2000:])
        trip = (case / "result/vehicleTrip.txt").read_text().strip().split(",")
        if complete and trip[3] == "******":
            raise AssertionError(trip)
        return cache.read_bytes(), float(trip[7]), result.stdout


class NetworkCacheTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.saved, cls.distance, _ = run_case(complete=True)

    def test_unchanged_and_moved(self):
        self.assertAlmostEqual(self.distance, 875.743, places=2)
        self.assertEqual(count(self.saved, DIRECT), 1)
        same, _, log = run_case(self.saved, reverse=True)
        self.assertNotIn("route cache is invalid", log)
        self.assertEqual(count(same, DIRECT), 2)
        # Re-inserting the same path also increases its count. A legal longer
        # route proves that a compatible row was actually used.
        alternative = self.saved.replace(b",000011,", b",000012,")
        warm, _, _ = run_case(alternative)
        self.assertEqual(count(warm, DETOUR), 2)
        changed, distance, log = run_case(self.saved, moved=True, complete=True)
        fresh, reference, _ = run_case(moved=True, complete=True)
        self.assertIn("route cache is invalid", log)
        self.assertEqual(changed, fresh)
        self.assertEqual(count(changed, DETOUR), 1)
        self.assertEqual(distance, reference)
        self.assertAlmostEqual(reference, 874.077, places=2)

    def test_network_changes(self):
        # Effective allow/deny sets are independent of input order.
        saved, _, _ = run_case(rules=("10,11,-,2-1,8-1",))
        same, _, log = run_case(saved, rules=("10,11,-,8-1,2-1",))
        self.assertNotIn("route cache is invalid", log)
        self.assertEqual(count(same, DIRECT), 2)
        for options in (dict(cross=True), dict(wider=True), dict(rules=("10,11,-,2-0",)),
                        dict(turns=("1,10,11,-,2-0",)), dict(probabilities=("10,11,0,2-0",))):
            with self.subTest(options=options):
                changed, _, log = run_case(self.saved, **options)
                fresh, _, _ = run_case(**options)
                self.assertIn("route cache is invalid", log)
                self.assertEqual(changed, fresh)
                self.assertEqual(count(changed, DIRECT if "cross" in options or "wider" in options
                                       else DETOUR), 1)

    def test_old_header_and_broken_path(self):
        header, row = self.saved.split(b"\n", 1)
        old = header.split(b"|network:", 1)[0] + b"\n" + row
        result, _, log = run_case(old)
        self.assertIn("route cache is invalid", log)
        self.assertEqual(result, self.saved)

        # Keep the key and all IDs valid. 12 and 11 are not connected.
        broken = row.replace(b"000010,000011,", b"000010,000012,000011,")
        self.assertNotEqual(row, broken)
        for bad in (broken, b"1,2-0,1\n", row.replace(b"000013,000002\n", b"000013\n")):
            with self.subTest(row=bad):
                self.assertNotEqual(row, bad)
                result, _, log = run_case(header + b"\n" + bad)
                self.assertIn("invalid line", log)
                self.assertEqual(result, self.saved)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
