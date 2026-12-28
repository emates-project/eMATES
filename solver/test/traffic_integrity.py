"""Check longitudinal separation, passage order and lane-specific discharge."""
import csv
from collections import defaultdict
from itertools import groupby
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from lane_preparation import prepare
from lane_horizon import dedicated


def check_motion(rows):
    previous = set()
    for ms, tick in groupby(rows, lambda r: r["ms"]):
        lanes = defaultdict(list)
        current = set()
        for r in tick:
            x, length, room = (float(r[k]) for k in ("x", "length", "room"))
            if not all(math.isfinite(v) for v in (x, length, room)):
                raise AssertionError(f"{ms} invalid position {r}")
            if int(r["changing"]) or min(x, room) < length / 2:
                continue
            lanes[r["road"], r["lane"]].append((x, r["id"], length))
        for lane, cars in lanes.items():
            cars.sort()
            for (x, back, a), (y, front, b) in zip(cars, cars[1:]):
                gap = y - x - (a + b) / 2
                if gap < -1e-7 or (lane, front, back) in previous:
                    raise AssertionError(f"{ms} {lane} {back}->{front} gap={gap:.9f} m or reversed")
                current.add((lane, back, front))
        previous = current


def check_passages(records, step_ms, max_mps, min_length):
    """Group observations at a directed section's exit detector, not by ID alone."""
    buckets = defaultdict(set)
    for ms, road, direction, lane, vehicle in records:
        key = ms, road, direction, lane
        if vehicle in buckets[key]:
            raise AssertionError(f"duplicate {key} {vehicle}")
        buckets[key].add(vehicle)
        if (len(buckets[key]) - 1) * min_length > max_mps * step_ms / 1000 + 1e-7:
            raise AssertionError(f"discharge {key} count={len(buckets[key])} {sorted(buckets[key])}")


def fork_case(span, family="2-1", observe=True):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        prepare(p, "right", span, family, 50, 4, False)
        dedicated(p, 1, 1, True)
        (p / "unsignalizedIntersection.txt").write_text("1\n")
        s = p / "signals"
        s.mkdir()
        (s / "000002.msf").write_text("0 86400000 180000 85000 95000\n")
        (s / "000002.msa").write_text("2\n2 0 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
        with (p / "init.txt").open("a") as f:
            f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                    "RIGHT_TURN_LANE_LENGTH=50\n")
        (p / "fixedGenerateTable.txt").write_text(
            "".join(f"{t},0,4,{family},0\n" for t in (1000, 17000)))
        (p / "trafficCounter.txt").write_text("1,1,2,-0.01,10000\n2,2,4,10,10000\n")
        args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "150000", "-s", "-L",
                "--output-monitor-d", "--no-generate-random-vehicle",
                "--no-cache-routing-read", "--no-cache-routing-write"]
        if family == "8-1":
            args.append("--gen-ev")
        env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE")
        env.pop("EMATES_TEST_OBSERVE", None)
        if observe:
            env["EMATES_TEST_OBSERVE"] = "1"
        run = subprocess.run(args, cwd=p, env=env, text=True, timeout=30,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode:
            raise AssertionError(run.stdout[-1600:])
        result = p / "result"
        motion = []
        if observe:
            with (p / "motion.csv").open() as f:
                motion = list(csv.DictReader(f))
        with (result / "routeObservations.csv").open() as f:
            exits = list(csv.DictReader(f))
        passages = []
        for number, (road, downstream) in enumerate(((1, 2), (2, 4)), 1):
            with (result / "inst" / f"trcd{number:06d}.txt").open() as f:
                for t, lane, vid, *_ in csv.reader(line for line in f if not line.startswith("#")):
                    passages.append((int(t), road, downstream, lane, vid))
        return motion, exits, passages, (result / "vehicleTrip.txt").read_bytes()


class TrafficIntegrity(unittest.TestCase):
    def test_injected_motion(self):
        def car(t, v, x, lane="a"):
            return dict(ms=t, road="r", lane=lane, id=v, length=4, x=x, room=80-x, changing=0)
        a = [car(100, "A", 8), car(100, "B", 13), car(100, "C", 8, "b")]
        check_motion(a)
        with self.assertRaisesRegex(AssertionError, "200 .*A->B gap=-1"):
            check_motion(a + [car(200, "A", 12), car(200, "B", 15)])
        with self.assertRaisesRegex(AssertionError, "200 .*B->A"):
            check_motion(a + [car(200, "A", 22), car(200, "B", 16)])

    def test_injected_passages(self):
        first = (100, "r", 1, "a", "A")
        pair = [first, (100, "r", 1, "a", "B")]
        check_passages([first, (200, "r", 1, "a", "B"), (100, "r", 1, "b", "C"),
                        (100, "r", -1, "a", "D")], 100, 25, 4)
        check_passages(pair, 200, 25, 4)
        with self.assertRaisesRegex(AssertionError, "discharge .*count=2"):
            check_passages(pair, 100, 25, 4)
        with self.assertRaisesRegex(AssertionError, "duplicate"):
            check_passages([first, first], 100, 25, 4)

    def test_emergency_braking(self):
        for family in ("2-1", "8-1"):
            with tempfile.TemporaryDirectory() as tmp:
                p = Path(tmp)
                prepare(p, "right", 65, family, 50, 4, False)
                dedicated(p, 1, 1, True)
                (p / "fixedGenerateTable.txt").write_text(
                    "".join(f"{t},0,4,{family},0\n" for t in (1000, 4000, 7000)))
                args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "20000", "-s", "-L",
                        "--no-generate-random-vehicle", "--no-cache-routing-read",
                        "--no-cache-routing-write"]
                if family == "8-1":
                    args.append("--gen-ev")
                for mode in ("stationary", "moving", "reverse", "boundary"):
                    with self.subTest(family=family, mode=mode):
                        run = subprocess.run(args, cwd=p, timeout=30, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            env=dict(os.environ, OMP_NUM_THREADS="1", EMATES_TEST_BRAKE=mode))
                        self.assertEqual(run.returncode, 0, run.stdout[-500:])

    def test_queue_release(self):
        for family in ("2-1", "8-1"):
            for span in (59, 60, 65):
                self.check_release(span, family)

    def check_release(self, span, family):
        with self.subTest(family=family, span=span):
            result = fork_case(span, family)
            rows, exits, passages, _ = result
            self.assertEqual(result[1:], fork_case(span, family, False)[1:])
            self.assertTrue(any(r["front"] for r in rows))
            self.assertTrue(any(float(r["speed"]) == 0 for r in rows))
            self.assertTrue(any(float(r["speed"]) > 1 for r in rows))
            self.assertEqual([r["actual_exit"] for r in exits], ["000004"] * 2)
            self.assertEqual(len(passages), 4)
            check_motion(rows)
            check_passages(passages, 100, 25, 4.4)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
