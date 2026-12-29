"""Account for turn-pocket delay from scheduled generation through exit."""
from collections import Counter
import csv
import os
from pathlib import Path
from statistics import mean
import subprocess
import sys
import tempfile
import unittest

import benchmark_support as benchmark
from right_turn_benchmark import prepare as prepare_turn
from lane_horizon import dedicated, DOWNSTREAM, UPSTREAM
from lane_preparation import prepare
from traffic_integrity import check_motion, check_passages


STEP = 100
CYCLE, RED = 180000, 85000
RELEASE = 125000
PEAK = [1000 + i * 3000 for i in range(24)]


def prepare_corridor(root, span, requests, downstream):
    # 0 -> A (1) -> B (2, right turn) -> [C (5)] -> 4.
    # The optional downstream signal is the only difference in the paired runs.
    prepare(root, "right", span, "2-1", 50, 4, False)
    dedicated(root, 1, 1, True)
    (root / "unsignalizedIntersection.txt").write_text("1\n")
    signals = root / "signals"
    signals.mkdir()
    (signals / "000002.msf").write_text(f"0 86400000 {CYCLE} {RED} {CYCLE-RED}\n")
    (signals / "000002.msa").write_text("2\n2 0 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
    detectors = "1,0,1,-0.01,10000\n2,1,2,-0.01,10000\n"
    if downstream:
        network = root / "network.txt"
        network.write_text(network.read_text().replace(",1,4,3", ",1,5,3")
                           .replace("4,11,2", "4,11,5") + "5,1111,2,4\n")
        with (root / "mapPosition.txt").open("a") as f:
            f.write(f"5,{span},-26,0\n")
        (root / "intersection/000005.txt").write_text("0,101\n100,1\n")
        detectors += "3,2,5,-0.01,10000\n"
        # Keep the control green from t=1 s, before the first possible arrival.
        red = RELEASE if downstream == "blocked" else 1000
        (signals / "000005.msf").write_text(f"0 86400000 360000 {red} {360000-red}\n")
        (signals / "000005.msa").write_text("2\n2 0 0 2 0 0\n1 0 0 2 0 0\n")
    (root / "trafficCounter.txt").write_text(detectors)
    (root / "inflowMonitor.txt").write_text("1,0\n")
    (root / "fixedGenerateTable.txt").write_text(
        "".join(f"{ms},0,4,2-1,0\n" for ms in requests))
    with (root / "init.txt").open("a") as f:
        f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                "RIGHT_TURN_LANE_LENGTH=50\nJAM_DISTANCE_PASSENGER=2\n")


def green(ms):
    return ms % CYCLE >= RED


def longest_run(ticks):
    last, current, longest = -2 * STEP, 0, 0
    for t in sorted(ticks):
        current = current + STEP if t == last + STEP else STEP
        longest = max(longest, current)
        last = t
    return longest


def occupancy(rows, exit_link, turn_lane):
    """At decision t, the last complete positions are from t - STEP."""
    queued, tail = set(), {}
    upstream, pocket = Counter(), Counter()
    for row in rows:
        t = int(row["ms"])
        if float(row["speed"]) < 0.1:
            if row["road"] == UPSTREAM:  # one incoming lane
                upstream[t] += 1
            if row["road"] == DOWNSTREAM and row["lane"] == turn_lane:
                pocket[t] += 1
                # A standing vehicle within two jam spacings of the stop line.
                if float(row["room"]) <= 2 * (float(row["length"]) + 2):
                    queued.add(t + STEP)
        if row["road"] == exit_link:
            x = float(row["x"])
            length = float(row["length"])
            # All cars use the same length and 2 m jam distance in this fixture.
            # Match VehiclePerceiver::_shouldStopByShortSpace at the entry.
            limited = (x - length / 2 < length + 2
                       and (float(row["speed"]) < 0.001 or float(row["accel"]) < 0))
            tail[t + STEP] = min(tail.get(t + STEP, (float("inf"), False)), (x, limited))
    blocked = {t for t, (_, limited) in tail.items() if limited}
    return blocked, queued, max(upstream.values(), default=0), max(pocket.values(), default=0)


class TurnDischarge(unittest.TestCase):
    def collect(self, root, span, seed, requests, downstream):
        prepare_corridor(root, span, requests, downstream)
        args = [DRIVER, "-d", str(root) + "/", "-c", "1", "-r", str(seed), "-t", "300000",
                "-s", "-L", "--output-monitor-d", "--no-generate-random-vehicle",
                "--no-cache-routing-read", "--no-cache-routing-write"]
        env = dict(os.environ, EMATES_TEST_OBSERVE="1", OMP_NUM_THREADS="1",
                   OMP_WAIT_POLICY="PASSIVE")
        for key in ("EMATES_TEST_MERGE", "EMATES_TEST_BRAKE", "EMATES_TEST_HOLD"):
            env.pop(key, None)
        run = subprocess.run(args, cwd=root, text=True, errors="replace", timeout=90,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        self.assertEqual(run.returncode, 0, run.stdout[-1600:])
        result = root / "result"
        with (root / "motion.csv").open() as f:
            motion = list(csv.DictReader(f))
        check_motion(motion)
        # Fixed requests have unique times. Their admission order need not be FIFO.
        with (result / "inst/iflw000001.txt").open() as f:
            entries = list(csv.reader(line for line in f if not line.startswith("#")))
        self.assertCountEqual([int(r[2]) for r in entries], requests, "missing or pending demand")
        generated = {r[5]: int(r[2]) for r in entries}
        admitted = {r[5]: int(r[0]) for r in entries}
        self.assertEqual(len(generated), len(entries))
        self.assertEqual(set(generated), {r["id"] for r in motion})
        with (result / "routeObservations.csv").open() as f:
            trips = list(csv.DictReader(f))
        self.assertCountEqual([r["vehicle_id"] for r in trips], generated.keys())
        with (result / "vehicleTrip.txt").open() as f:
            completed = list(csv.reader(line for line in f if not line.startswith("#")))
        self.assertCountEqual([row[0] for row in completed], generated.keys())
        elapsed = {row[0]: int(row[4]) for row in completed}
        for row in trips:
            self.assertEqual((row["status"], row["requested_goal"], row["actual_exit"]),
                             ("exited", "000004", "000004"), row)
            for key in ("goal_changes", "search_failures", "prohibited_entries", "relaxed_choices"):
                self.assertEqual(row[key], "0", row)

        def passages(n, origin, dest):
            with (result / "inst" / f"trcd{n:06d}.txt").open() as f:
                rows = csv.reader(line for line in f if not line.startswith("#"))
                hits = [(int(t), origin, dest, lane, v) for t, lane, v, *_ in rows]
            check_passages(hits, STEP, 25, 4.4)
            self.assertCountEqual([hit[-1] for hit in hits], generated.keys(),
                                  f"missing or repeated passage at {n}")
            self.assertEqual(len({hit[3] for hit in hits}), 1)
            return {v: t for t, _, _, _, v in hits}, hits[0][3]

        a, _ = passages(1, 0, 1)
        b, lane = passages(2, 1, 2)
        if downstream:
            c, _ = passages(3, 2, 5)
            if downstream == "blocked":
                self.assertGreaterEqual(min(c.values()), RELEASE)
            for vid in c:
                self.assertGreater(c[vid], b[vid])

        delays = {}
        for row in trips:
            v = row["vehicle_id"]
            start, end = int(row["start_ms"]), int(row["recorded_ms"])
            self.assertEqual(start, admitted[v])
            intervals = (start - generated[v], a[v] - start, b[v] - a[v], end - b[v])
            self.assertGreaterEqual(min(intervals), 0, row)
            self.assertEqual(sum(intervals[1:]), elapsed[v])
            self.assertEqual(sum(intervals), end - generated[v])
            delays[generated[v]] = intervals

        exit_link = "000002000005" if downstream else "000002000004"
        blocked, queued, upstream, pocket = occupancy(motion, exit_link, lane)
        times = sorted(b.values())
        self.assertTrue(all(map(green, times)), times)
        if requests == PEAK:
            # This demand fits in the first green with both pocket lengths.
            self.assertLess(times[-1], CYCLE, "queue did not clear during the first green")
            self.assertGreater(upstream, 0, "did not exercise spillback past A")
            self.assertGreater(pocket, 1, "expected a queue at B")
        self.assertTrue(any(not green(t) for t in queued), "expected red-light queue")
        # Include only pairs with an uninterrupted green and available exit.
        headways = [y - x for x, y in zip(times, times[1:])
                    if all(green(t) and t not in blocked for t in range(x, y + STEP, STEP))]
        self.assertTrue(headways, times)
        green_queue = {t for t in queued if green(t)}
        blocked_ms = len(green_queue & blocked) * STEP
        open_stop = longest_run(green_queue - blocked - set(times))
        self.assertLess(open_stop, CYCLE - RED, "standing queue lost an entire open green")
        caps = {r["id"]: int(r["limits"]) for r in motion}
        if requests == PEAK:
            # All 23 headways must be observable in that green, without a
            # blocked exit or the last-resort per-step movement bound.
            self.assertEqual(len(headways), len(requests) - 1)
            self.assertEqual(sum(caps.values()), 0)
        means = [round(mean(col) / 1000, 3) for col in zip(*delays.values())]
        print(f"span={span} seed={seed} vehicles={len(delays)} downstream={downstream} "
              f"mean_s(wait,admit-A,A-B,B-exit)={means} "
              f"green_open_headway_ms(n,mean,max)={len(headways)},{mean(headways):.1f},{max(headways)} "
              f"peak_stopped(upstream,pocket)={upstream},{pocket} "
              f"queued_ms(red,green_blocked)={len(queued-green_queue)*STEP},{blocked_ms} "
              f"longest_green_open_stop_ms={open_stop} motion_caps={sum(caps.values())}",
              flush=True)
        return delays, blocked_ms

    def scenario(self, span, seed, requests=PEAK, downstream=None):
        with tempfile.TemporaryDirectory() as tmp:
            return self.collect(Path(tmp), span, seed, requests, downstream)

    def test_departure_lanes(self):
        # 終端を取り違えた車両だけでなく、未流入・途中削除も検出する。
        # Stop demand before the end. Account for every request, including
        # those delayed at the origin, and check the actual exit of each car.
        used = {}
        for goal in (2, 3, 4):
            with tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                events = prepare_turn(root, 900, 1)
                demand = [(t, a, goal if a == 1 else b) for t, a, b in events
                          if t < (80000 if a == 1 else 120000)]
                (root / "fixedGenerateTable.txt").write_text("".join(
                    f"{t},{a},{b},20,0\n" for t, a, b in demand))
                (root / "inflowMonitor.txt").write_text("1,1\n")
                benchmark.simulate(DRIVER, root, 310000)
                trips, states = benchmark.outcomes(root, 310000)
                self.assertEqual(states, {"exited": len(demand)})
                self.assertCountEqual(
                    [(int(r["requested_origin"]), int(r["actual_exit"])) for r in trips.values()],
                    [(a, b) for _, a, b in demand])
                for r in trips.values():
                    self.assertEqual(r["requested_goal"], r["actual_exit"], r)
                    self.assertEqual(r["goal_changes"], "0", r)
                    self.assertEqual(r["prohibited_entries"], "0", r)
                with (root / "result/inst/iflw000001.txt").open() as f:
                    entries = list(csv.reader(line for line in f if not line.startswith("#")))
                self.assertCountEqual([int(r[2]) for r in entries],
                                      [t for t, a, _ in demand if a == 1])
                used[goal] = {r[4] for r in entries}
        # 左右の専用分岐に向かう入口は異なる。直進は両方使える。
        # The turn pockets are fed separately. Through traffic can use both.
        self.assertTrue(used[2].isdisjoint(used[4]))
        self.assertEqual(used[3], used[2] | used[4])

    def test_mixed_departure_queue(self):
        # 先行右折車の直後に2台。右折車が待つ間も直進車には別車線がある。
        # The first right turn occupies its lane. Either order of the two
        # next requests should allow the through vehicle into the free lane.
        for goals in ((3, 2), (2, 3)):
            with self.subTest(goals=goals), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                prepare_turn(root, 0, 1)
                (root / "fixedGenerateTable.txt").write_text(
                    "1000,1,2,20,0\n" + "".join(f"1100,1,{goal},20,0\n" for goal in goals))
                (root / "inflowMonitor.txt").write_text("1,1\n")
                benchmark.simulate(DRIVER, root, 80000)
                trips, states = benchmark.outcomes(root, 80000)
                self.assertEqual(states, {"exited": 3})
                with (root / "result/inst/iflw000001.txt").open() as f:
                    first, through, turn = csv.reader(line for line in f if not line.startswith("#"))
                self.assertEqual(first[4], turn[4])
                self.assertNotEqual(first[4], through[4])
                self.assertLess(int(through[0]), int(turn[0]))
                for entry, goal in zip((first, through, turn), (2, 3, 2)):
                    self.assertEqual(int(trips[entry[5]]["actual_exit"]), goal)

    def test_turn_pocket(self):
        for span in (60, 65):
            for seed in (1, 2):
                with self.subTest(span=span, seed=seed):
                    self.scenario(span, seed)

    def test_light_demand(self):
        delays, blocked = self.scenario(60, 1, [1000, 101000, 121000])
        self.assertEqual(blocked, 0)
        self.assertEqual(sum(row[0] for row in delays.values()), 0)

    def test_origin_wait(self):
        # A new request every tick fills the origin faster than it can admit traffic.
        delays, _ = self.scenario(60, 1, [1000 + STEP * i for i in range(6)])
        self.assertGreater(sum(row[0] for row in delays.values()), 0)

    def test_downstream_storage(self):
        requests = PEAK[:12]
        clear, free_ms = self.scenario(60, 1, requests, "open")
        held, blocked_ms = self.scenario(60, 1, requests, "blocked")
        self.assertEqual(clear.keys(), held.keys())
        self.assertEqual(free_ms, 0)
        self.assertGreater(blocked_ms, free_ms)
        # No calibration to older, physically impossible discharge times.
        self.assertGreater(sum(sum(held[t]) - sum(clear[t]) for t in clear), 0)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
