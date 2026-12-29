"""Exercise an unstarted mandatory shift, a legal recovery and a directed repeat."""
import csv
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from lane_horizon import events
from lane_preparation import prepare


OPENING_DETECTOR_M = 40


def run_case(span, family, trace, *, dynamic=True, mode="turn"):
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        prepare(root, "right", span, family, 50, 3 if mode == "through" else 4, True)
        if mode == "opening":
            # The skew leaves the right lane out of reach on the entry tick.
            # At 80 km/h, waiting for the next 5 s update forces a return via 3.
            path = root / "mapPosition.txt"
            path.write_text(path.read_text().replace("0,-400,0,0", "0,-400,-180,0"))
            (root / "fixedGenerateTable.txt").write_text(f"6000,0,4,{family},0\n")
            with (root / "init.txt").open("a") as f:
                f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n")
        if mode == "direct":
            # Allow a shift on the 400 m upstream section to reach the right entry.
            path = root / "intersection/000001.txt"
            path.write_text(path.read_text().replace("1,103", "1,102"))
        if mode != "through":
            # A legal return via 3 -> 6 -> 5 -> 1. For the through control 3 is the goal.
            net = root / "network.txt"
            net.write_text(net.read_text().replace("3,11,2", "3,1111,2,6")
                           .replace("5,11,1", "5,1111,1,6") + "6,1111,3,5\n")
            with (root / "mapPosition.txt").open("a") as f:
                f.write(f"6,{span + 300},300,0\n")
            (root / "unsignalizedIntersection.txt").write_text("1\n2\n3\n5\n6\n")
        if mode == "restricted":
            (root / "trafficControlIntersection.txt").write_text(f"1,2,3,-,{family}\n")
        # Count the skewed approach after the shift. Near the skewed entry,
        # equal offsets on the two lanes are different cross sections.
        station = OPENING_DETECTOR_M if mode == "opening" else 2
        (root / "trafficCounter.txt").write_text(
            f"1,1,2,{station},10000\n2,2,3,5,10000\n3,2,4,5,10000\n")
        with (root / "init.txt").open("a") as f:
            if mode == "slow":
                f.write("ERROR_VELOCITY=1\n")
            f.write(f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n"
                    f"FLAG_TRACE_LANE_LOOKAHEAD={str(trace).lower()}\n")
        args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "250000", "-s", "-g", "-L",
                "--output-monitor-d", "--no-generate-random-vehicle",
                "--no-cache-routing-read", "--no-cache-routing-write"]
        if family == "8-1":
            args.append("--gen-ev")
        proc = subprocess.run(args, cwd=root, text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=30, errors="replace",
                              env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
        if proc.returncode:
            raise AssertionError(proc.stdout[-2000:])
        result = root / "result"
        files = [result / name for name in ("routeObservations.csv", "routeEvents.csv",
                                             "vehicleTrip.txt")] + [root / "motion.txt"]
        counters = [result / "inst" / f"trcd{i:06d}.txt" for i in (1, 2, 3)]
        times = [[int(line.split(",")[0]) for line in file.read_text().splitlines()
                  if line and not line.startswith("#")] for file in counters]
        with files[0].open() as f:
            arrival, = csv.DictReader(f)
        return proc.stdout, times, arrival, [p.read_bytes() for p in files + counters]


class LaneTraversals(unittest.TestCase):
    def test_replay(self):
        log = subprocess.check_output([EXE, "--replay"], text=True, timeout=10)
        opportunities = events(log, "lane_opportunity")
        self.assertEqual(len(opportunities), 6)
        requests = {r["vehicle"]: r for r in opportunities}
        self.assertEqual([r["vehicle"] for r in opportunities if r["missed"] == "1"], ["miss"])
        miss = requests["miss"]
        self.assertEqual((miss["state"], miss["planned"], miss["actual"], miss["deferred"],
                          miss["recovery"]), ("unstarted", "4", "3", "10", "found"))
        self.assertEqual(requests["abort"]["state"], "aborted")
        self.assertEqual(requests["wait"]["gap_waits"], "10")
        self.assertEqual(requests["wait"]["state"], "finished")
        self.assertEqual(requests["optional"]["mandatory"], "0")
        repeats = [r for r in events(log, "lane_traversal") if "repeat_of" in r]
        self.assertEqual(len(repeats), 6)
        for r in repeats:
            self.assertEqual((r["from"], r["via"], r["repeat_of"], r["return_ms"]),
                             ("1", "2", "1", "75900"))
            self.assertEqual(r["context"], {"via": "waypoint", "charge": "charging",
                                            "miss": "missed_shift"}.get(r["vehicle"], "other"))

    def check_case(self, span, family, dynamic, mode):
        log, times, arrival, outputs = run_case(span, family, True, dynamic=dynamic, mode=mode)
        if mode in ("turn", "slow", "opening"):
            quiet, _, _, reference = run_case(span, family, False, dynamic=dynamic, mode=mode)
            self.assertFalse(events(quiet, "lane_traversal"))
            self.assertFalse(events(quiet, "lane_opportunity"))
            self.assertTrue(outputs == reference, "trace changed motion, RNG or files")

        goal = "000003" if mode == "through" else "000004"
        self.assertEqual(arrival["status"], "exited", arrival)
        for key in ("requested_goal", "final_goal", "actual_exit"):
            self.assertEqual(arrival[key], goal, arrival)
        for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
            self.assertEqual(arrival[key], "0", arrival)
        self.assertNotIn("enters intersection while lane changing", log)
        path = events(log, "lane_traversal")
        self.assertEqual([int(r["order"]) for r in path], list(range(1, len(path) + 1)))
        approach = [r for r in path if (r["from"], r["via"]) == ("000001", "000002")]
        self.assertEqual(len(approach), len(times[0]))
        self.assertTrue(all(r["goal"] == r["exit"] == goal for r in path))
        first = approach[0]
        entry = int(first["time_ms"])
        moves = [s for s in events(log, "lane_shift") if s["section"] == "000001000002"]
        requests = [r for r in events(log, "lane_opportunity") if r["order"] == first["order"]]

        # Columns in the regression driver are post-step speed [m/ms], planned
        # entry speed [m/ms], lane length [m], interventions and nonpositive gaps.
        samples = {int(t[0]): t for line in outputs[3].splitlines() for t in [line.split()]}
        self.assertTrue(all(row[10:] == [b"0", b"0"] for row in samples.values()))
        speed = lambda t: 1000 * float(samples[t][5])
        for t in range(entry - 1900, entry + 1, 100):
            change = speed(t) - speed(t - 100)
            self.assertGreaterEqual(change, -0.500001)
            self.assertLessEqual(change, 0.300001)
        # Check the plan at the last approach tick, before postact replaces it.
        target = 1000 * float(samples[entry - 100][8])
        if mode in ("slow", "direct", "through", "opening") or span == 58:
            self.assertEqual(target, 0)
            speed_limit = 80 if mode == "opening" else 60
            self.assertGreater(speed(entry), 0.95 * speed_limit / 3.6)
        else:
            self.assertGreater(target, 0)
            self.assertLessEqual(speed(entry), target + 1e-6)
            # 3.5 m at 10 km/h takes 13 ticks. Include one tick of carry-over
            # and the worst-case 3 m/s² acceleration on the remaining twelve.
            self.assertLessEqual(1.3 * (target + 1.8), float(samples[entry][9]) + 1e-6)

        if mode == "slow":
            # A 1 km/h lateral speed leaves no certified entry speed. Do not
            # force the move or block the legal recovery just to avoid a loop.
            first, again = approach
            self.assertEqual([len(xs) for xs in times], [2, 1, 1])
            request, = requests
            self.assertEqual((request["planned"], request["actual"], request["state"],
                              request["missed"], request["recovery"]),
                             ("000004", "000003", "unstarted", "1", "found"))
            self.assertEqual(request["gap_waits"], "0")
            self.assertGreater(int(request["deferred"]), 0)
            self.assertEqual({s["event"] for s in moves}, {"defer"})
            self.assertEqual((again["actual"], again["repeat_of"], again["context"]),
                             ("000004", first["order"], "missed_shift"))
            elapsed = int(again["time_ms"]) - entry
            self.assertEqual(int(again["return_ms"]), elapsed)
            self.assertLessEqual(abs(elapsed - (times[0][1] - times[0][0])), 400)
            self.assertGreater(int(arrival["recorded_ms"]), times[2][0])
            return

        self.assertEqual([len(xs) for xs in times], [1, 1, 0] if mode == "through" else [1, 0, 1])
        self.assertEqual(first["actual"], goal)
        self.assertFalse(any("repeat_of" in r or r["missed"] == "1" for r in path))
        self.assertLess(int(arrival["recorded_ms"]) - int(arrival["start_ms"]), 75000)
        if mode in ("direct", "through"):
            self.assertFalse(moves)
            self.assertFalse(requests)
            if mode == "direct":
                self.assertEqual(first["lane"], "00020101")
            return
        request, = requests
        self.assertEqual((request["mandatory"], request["planned"], request["actual"],
                          request["gap_waits"], request["deferred"], request["state"]),
                         ("1", goal, goal, "0", "0", "finished"))
        self.assertEqual([s["event"] for s in moves], ["start", "finish"])
        # At the skewed entrance the overlap opens one tick after entry.
        expected = entry + (200 if mode == "opening" else 100)
        self.assertEqual(int(moves[0]["time_ms"]), expected)
        self.assertEqual(int(request["time_ms"]), expected)
        self.assertLess(float(moves[0]["distance_m"]), float(moves[1]["distance_m"]))
        self.assertLess(float(moves[1]["distance_m"]), float(samples[entry][9]))
        if mode == "opening":
            self.assertLess(float(moves[1]["distance_m"]), OPENING_DETECTOR_M)
            self.assertLess(int(moves[1]["time_ms"]), times[0][0])

    def test_loop(self):
        for family in ("2-1", "8-1"):
            for dynamic in (False, True):
                for mode, span in (("turn", 20), ("turn", 30), ("turn", 58), ("direct", 30),
                                   ("through", 30), ("slow", 30), ("restricted", 30),
                                   ("opening", 100)):
                    with self.subTest(family=family, dynamic=dynamic, mode=mode, span=span):
                        self.check_case(span, family, dynamic, mode)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
