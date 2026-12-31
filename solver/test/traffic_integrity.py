"""Check longitudinal separation, passage order and lane-specific discharge."""
import csv
from collections import defaultdict
from itertools import combinations, groupby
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
            # Include the entrance even while the rear still spans the junction.
            if int(r["changing"]) or room < length / 2:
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


def fork_case(span, family="2-1", observe=True, *, side="right", follower_goal=4,
              lead_count=1, lead_goal=4, pocket=50):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        prepare(p, side, span, family, 50, 4, False)
        dedicated(p, 1, 1, True)
        if side == "left":
            # A 1->3 split gives the left turn its own pocket in left-hand traffic.
            # The other two lanes connect to the through destination only.
            (p / "network.txt").write_text(
                "0,11,1\n1,1111,0,2\n2,311111,1,3,4\n3,11,2\n4,11,2\n")
            (p / "intersection/000002.txt").write_text(
                "0,201\n1,101\n2,101\n100,201\n200,101\n100,3\n200,3\n")
        (p / "unsignalizedIntersection.txt").write_text("1\n")
        s = p / "signals"
        s.mkdir()
        (s / "000002.msf").write_text("0 86400000 180000 85000 95000\n")
        (s / "000002.msa").write_text("2\n2 0 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
        with (p / "init.txt").open("a") as f:
            f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                    f"RIGHT_TURN_LANE_LENGTH={pocket}\n")
        starts = [1000 + i * 4000 for i in range(lead_count)]
        (p / "fixedGenerateTable.txt").write_text(
            "".join(f"{t},0,{lead_goal},{family},0\n" for t in starts)
            + f"{max(17000, starts[-1] + 4000)},0,{follower_goal},{family},0\n")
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


def overlap(a, b, tolerance_m=1e-7):
    """Separating axes of two oriented bodies in a common horizontal plane."""
    def axes(row):
        x, y = float(row["dx"]), float(row["dy"])
        norm = math.hypot(x, y)
        return (x / norm, y / norm), (-y / norm, x / norm)

    def radius(row, axis):
        return sum(float(row[k]) * abs(u * axis[0] + v * axis[1]) / 2
                   for k, (u, v) in zip(("length", "width"), axes(row)))

    delta = [float(a[k]) - float(b[k]) for k in ("px", "py")]
    for u, v in axes(a) + axes(b):
        if abs(delta[0] * u + delta[1] * v) + tolerance_m >= radius(a, (u, v)) + radius(b, (u, v)):
            return False
    return True


def merge_case(delay, family="2-1", *, independent=False, hold=False, three=False):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        prepare(p, "right", 60, family, 50, 4, False)
        (p / "network.txt").write_text(
            "0,11,1\n1,111211,0,2,3\n2,21,1\n3,11,1\n" if independent else
            "0,11,1\n1,111111,0,2,3\n2,11,1\n3,11,1\n")
        (p / "mapPosition.txt").write_text(
            "0,-100,0,0\n1,0,0,0\n2,100,0,0\n3,0,100,0\n")
        (p / "intersection/000002.txt").unlink()
        (p / "intersection/000001.txt").write_text(
            "0,101\n200,102\n100,1\n0,201\n100,201\n200,1\n" if independent else
            "0,101\n200,101\n100,1\n0,201\n100,201\n200,1\n")
        (p / "unsignalizedIntersection.txt").write_text("1\n")
        (p / "fixedGenerateTable.txt").write_text(
            f"4000,0,2,{family},0\n4000,3,2,{family},0\n")
        if three:
            (p / "network.txt").write_text(
                "0,11,1\n1,11111111,0,4,2,3\n2,11,1\n3,11,1\n4,11,1\n")
            with (p / "mapPosition.txt").open("a") as f:
                f.write("4,0,-100,0\n")
            (p / "intersection/000001.txt").write_text(
                "".join(f"{i*100},{j*100+1}\n" for i in range(4) for j in range(4) if i != j))
            with (p / "fixedGenerateTable.txt").open("a") as f:
                f.write(f"4000,4,2,{family},0\n")
        args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "40000", "-s", "-L",
                "--no-generate-random-vehicle", "--no-cache-routing-read",
                "--no-cache-routing-write"]
        if family == "8-1":
            args.append("--gen-ev")
        env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE",
                   EMATES_TEST_OBSERVE="1", EMATES_TEST_MERGE=str(delay),
                   EMATES_TEST_HOLD=str(int(hold)))
        run = subprocess.run(args, cwd=p, timeout=30, text=True, env=env,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode:
            raise AssertionError((run.returncode, run.stdout[-1200:]))
        with (p / "motion.csv").open() as f:
            rows = [r for r in csv.DictReader(f) if int(r["ms"]) >= 8100]
        with (p / "result/routeObservations.csv").open() as f:
            exits = list(csv.DictReader(f))
        return rows, exits


class TrafficIntegrity(unittest.TestCase):
    def test_merge(self):
        for delay, family, independent, hold in (
                (0, "2-1", False, False), (-1, "2-1", False, False),
                (1, "8-1", False, False), (0, "8-1", False, True),
                (0, "2-1", True, False)):
            with self.subTest(delay=delay, family=family, independent=independent, hold=hold):
                rows, exits = merge_case(delay, family, independent=independent, hold=hold)
                self.assertEqual([r["actual_exit"] for r in exits], ["000002"] * 2)
                self.assertEqual(len({r["lane"] for r in rows[:2]}), 2)
                self.assertTrue(all(r["road"] == "000001" for r in rows[:2]))
                check_motion(rows)
                entries = {}
                for tick, group in groupby(rows, lambda r: r["ms"]):
                    cars = list(group)
                    if len(cars) == 2:
                        self.assertFalse(overlap(*cars), (tick, cars))
                    for car in cars:
                        if car["road"] == "000001000002":
                            entries.setdefault(car["id"], (int(tick), car["lane"]))
                self.assertEqual(len(entries), 2)
                self.assertEqual(len({lane for t, lane in entries.values()}), 2 if independent else 1)
                times = [t for t, lane in entries.values()]
                if independent:
                    self.assertEqual(times[0], times[1])
                    self.assertTrue(all(int(car["limits"]) == 0 for car in rows))
                else:
                    self.assertLess(times[0], times[1])
                    self.assertEqual(next(iter(entries)), "000001" if delay < 0 else "000000")
                if hold:
                    stopped = [r for r in rows if r["road"] == "000001000002"
                               and float(r["speed"]) == 0 and float(r["x"]) < float(r["length"]) / 2]
                    self.assertGreaterEqual(len(stopped), 10)

    def test_three_approaches(self):
        rows, exits = merge_case(0, three=True)
        self.assertEqual([r["actual_exit"] for r in exits], ["000002"] * 3)
        self.assertEqual(len({r["lane"] for r in rows[:3]}), 3)
        check_motion(rows)
        for tick, group in groupby(rows, lambda r: r["ms"]):
            for a, b in combinations(group, 2):
                self.assertFalse(overlap(a, b), (tick, a, b))

    def test_fork_queue_recognition(self):
        for side in ("right", "left"):
            for family in ("2-1", "8-1"):
                for span in (59, 60, 65):
                    with self.subTest(side=side, family=family, span=span):
                        result = fork_case(span, family, side=side)
                        rows, exits, passages, _ = result
                        self.assertEqual(result[1:], fork_case(span, family, False, side=side)[1:])
                        self.assertFalse(any(int(r["limits"]) or int(r["contacts"]) for r in rows))
                        self.assertTrue(any(float(r["speed"]) == 0 for r in rows))
                        self.assertTrue(any(float(r["speed"]) > 1 for r in rows))
                        self.assertEqual([r["actual_exit"] for r in exits], ["000004"] * 2)
                        check_motion(rows)
                        check_passages(passages, 100, 25, 4.4)
                        self.assertEqual(len(passages), 4)
                        self.check_fork_approach(rows, turning=True)

    def test_through_ignores_turn_queue(self):
        for side in ("right", "left"):
            with self.subTest(side=side):
                rows, exits, _, _ = fork_case(60, side=side, follower_goal=3)
                self.assertCountEqual([r["actual_exit"] for r in exits], ["000004", "000003"])
                check_motion(rows)
                self.check_fork_approach(rows, turning=False)

    def test_sibling_queue_separation(self):
        # 5台なら最後尾の後端が共用車線に残る。4台なら両車が別の枝にいる。
        # Five cars leave an overhang. Four put both centres on different branches.
        # 37 mでは車体の傾き、短い単路では交差点出口からの分岐を検査。
        # At 37 m only yaw causes interference. The short section splits at its inlet.
        for span, pocket, count in ((100, 30, 5), (100, 30, 4), (100, 37, 3), (39, 50, 4)):
            for goal in (3, 4):
                with self.subTest(span=span, pocket=pocket, count=count, goal=goal):
                    rows, exits, _, _ = fork_case(
                        span, lead_count=count, pocket=pocket, lead_goal=7 - goal, follower_goal=goal)
                    self.assertCountEqual([r["actual_exit"] for r in exits],
                                          [f"{7 - goal:06d}"] * count + [f"{goal:06d}"])
                    for tick, batch in groupby(rows, lambda r: r["ms"]):
                        cars = list(batch)
                        for a, b in combinations(cars, 2):
                            self.assertFalse(overlap(a, b), (tick, a, b))
                    self.assertTrue(all(float(r["accel"]) >= -5.000001 for r in rows))
                    stopped = {r["id"]: r for r in rows if r["ms"] == "80000"}
                    tail, car = stopped[f"{count - 1:06d}"], stopped[f"{count:06d}"]
                    self.assertNotEqual(tail["lane"], car["lane"])
                    self.assertEqual(float(tail["x"]) < float(tail["length"]) / 2, count == 5)
                    self.assertEqual(tail["lane"][:4] == car["lane"][:4], count != 5)
                    self.assertEqual(car["leader"], "Vehicle ID:" + tail["id"])
                    self.assertGreater(float(car["front"]), 0)
                    self.assertLess(float(car["speed"]), 0.05)

    def check_fork_approach(self, rows, turning):
        # Only two vehicles. After the leader has entered the pocket, check
        # visibility while the follower is still upstream of junction 1.
        leader = {int(r["ms"]): r for r in rows if r["id"] == "000000"}
        follower = {int(r["ms"]): r for r in rows if r["id"] == "000001"}
        upstream, approach = "000000000001", "000001000002"
        before = [t for t, r in follower.items() if r["road"] == upstream
                  and float(r["room"]) < 12 and t - 100 in leader
                  and leader[t - 100]["road"] == approach]
        self.assertTrue(before, "no upstream observations with a downstream queue")
        for t in range(before[0], 70001, 100):
            row = follower[t]
            self.assertEqual(bool(row["front"]), turning, row)
            self.assertEqual(row["leader"], "Vehicle ID:000000" if turning else "", row)
            self.assertGreaterEqual(float(row["accel"]), -5.000001, row)
            if not turning:
                continue
            # The reported gap describes pre-move positions at t - 100 ms.
            gap = float(row["front"])
            self.assertGreaterEqual(gap, -1e-7, row)
            a, b = leader[t - 100], follower[t - 100]
            if t > before[0]:
                # The same longitudinal gap must hold through every connector.
                expected = float(b["front"]) + 0.1 * (float(a["speed"]) - float(b["speed"]))
                self.assertAlmostEqual(gap, expected, places=6, msg=row)
            if (a["road"], a["lane"]) == (b["road"], b["lane"]):
                actual = float(a["x"]) - float(b["x"]) - (
                    float(a["length"]) + float(b["length"])) / 2
                self.assertAlmostEqual(gap, actual, places=6, msg=row)
        a, b = leader[70000], follower[70000]
        self.assertEqual((a["road"], b["road"]), (approach, approach))
        self.assertEqual(a["lane"] == b["lane"], turning)
        if turning:
            self.assertAlmostEqual(float(b["front"]), 2.0, delta=0.1)
            self.assertLess(float(b["speed"]), 0.05)

    def test_injected_motion(self):
        def car(t, v, x, lane="a"):
            return dict(ms=t, road="r", lane=lane, id=v, length=4, x=x, room=80-x, changing=0)
        a = [car(100, "A", 8), car(100, "B", 13), car(100, "C", 8, "b")]
        check_motion(a)
        with self.assertRaisesRegex(AssertionError, "gap=-3.99"):
            check_motion([car(100, "A", .18), car(100, "B", .19)])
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
                with (p / "init.txt").open("a") as f:
                    f.write("\nFLAG_OUTPUT_MOTION_DIAGNOSTICS=true\n")
                for mode in ("stationary", "moving", "reverse", "boundary"):
                    with self.subTest(family=family, mode=mode):
                        run = subprocess.run(args, cwd=p, timeout=30, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            env=dict(os.environ, OMP_NUM_THREADS="1", EMATES_TEST_BRAKE=mode))
                        self.assertEqual(run.returncode, 0, run.stdout[-500:])
                        if mode == "stationary":
                            with (p / "result/motionDiagnostics.csv").open() as f:
                                events = list(csv.DictReader(f))
                            self.assertEqual(len(events), 2)
                            for event in events:
                                self.assertEqual(event["bound"], "front")
                                self.assertEqual(event["clearance_limited"], "1")
                                self.assertEqual(event["excess"], "1")
                                for key, value in (("room_m", .5), ("before_mps", 10),
                                                   ("after_mps", 5), ("requested_mps2", -5),
                                                   ("actual_mps2", -50)):
                                    self.assertAlmostEqual(float(event[key]), value)



if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
