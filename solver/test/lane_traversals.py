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


def run_case(span, family, trace):
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        prepare(root, "right", span, family, 50, 4, True)
        net = root / "network.txt"
        net.write_text(net.read_text().replace("3,11,2", "3,1111,2,6")
                       .replace("5,11,1", "5,1111,1,6") + "6,1111,3,5\n")
        with (root / "mapPosition.txt").open("a") as f:
            f.write(f"6,{span + 300},300,0\n")
        (root / "unsignalizedIntersection.txt").write_text("1\n2\n3\n5\n6\n")
        (root / "trafficCounter.txt").write_text(
            "1,1,2,2,10000\n2,2,3,5,10000\n3,2,4,5,10000\n")
        with (root / "init.txt").open("a") as f:
            f.write("FLAG_DYNAMIC_LANE_LOOKAHEAD=true\n"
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

    def test_loop(self):
        for family in ("2-1", "8-1"):
            for span in (20, 30, 58):
                with self.subTest(family=family, span=span):
                    log, times, arrival, outputs = run_case(span, family, True)
                    quiet, _, _, reference = run_case(span, family, False)
                    self.assertFalse(events(quiet, "lane_traversal"))
                    self.assertFalse(events(quiet, "lane_opportunity"))
                    self.assertTrue(outputs[3])
                    self.assertTrue(outputs == reference, "trace changed motion, RNG or files")
                    self.assertEqual((arrival["status"], arrival["actual_exit"]),
                                     ("exited", "000004"))
                    path = events(log, "lane_traversal")
                    self.assertEqual([int(r["order"]) for r in path],
                                     list(range(1, len(path) + 1)))
                    approach = [r for r in path if (r["from"], r["via"]) == ("000001", "000002")]
                    self.assertEqual(len(approach), len(times[0]))
                    self.assertEqual(len(times[2]), 1)
                    self.assertEqual(approach[-1]["actual"], "000004")
                    self.assertTrue(all(r["goal"] == r["exit"] == "000004" for r in path))
                    missed = [r for r in events(log, "lane_opportunity") if r["missed"] == "1"]
                    if not times[1]:
                        self.assertEqual(len(approach), 1)
                        self.assertFalse(missed)
                        self.assertFalse(any("repeat_of" in r for r in path))
                        continue
                    self.assertLess(span, 58)
                    self.assertEqual(len(times[1]), 1)
                    first, again = approach
                    self.assertEqual(len(missed), 1)
                    request = missed[0]
                    self.assertEqual((request["order"], request["planned"], request["actual"],
                                      request["state"], request["recovery"]),
                                     (first["order"], "000004", "000003", "unstarted", "found"))
                    self.assertGreater(int(request["deferred"]), 0)
                    self.assertEqual((again["repeat_of"], again["context"]),
                                     (first["order"], "missed_shift"))
                    elapsed = int(again["time_ms"]) - int(first["time_ms"])
                    self.assertEqual(int(again["return_ms"]), elapsed)
                    # The detector is 2 m downstream, crossed at different entry speeds.
                    self.assertLessEqual(abs(elapsed - (times[0][1] - times[0][0])), 400)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
