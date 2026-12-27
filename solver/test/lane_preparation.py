"""Run lane_preparation.py /path/to/advmates-calc --case lookahead|boundary."""

import argparse
import csv
import itertools
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


# Distances between node centres, and the resulting clear lengths between A and B.
SPANS = ((20, 11.5), (30, 21.5), (58, 49.5))


def prepare(root, side, x, family, threshold, goal, fallback):
    def write(name, *lines):
        (root / name).write_text("\n".join(lines) + "\n", encoding="ascii")

    # Origin 0 -> A (1) -> B (2). Both lanes at B lead straight to 3,
    # but only the lane on the requested turn side also connects to 4.
    right = side == "right"
    network = ["0,22,1", "1,2222,0,2",
               "2,221111,1,4,3" if right else "2,221111,1,3,4",
               "3,11,2", "4,11,2"]
    positions = ["0,-400,0,0", "1,0,0,0", f"2,{x},0,0",
                 f"3,{x + 300},0,0", f"4,{x},{-300 if right else 300},0"]
    at_a = ["0,103", "1,102", "100,3", "101,2"]
    if fallback:
        # Only the side road from 5 can enter the right lane at A. Vehicles
        # from 0 must accept the left lane, then change between A and B.
        network[1] = "1,222211,0,2,5"
        network.append("5,11,1")
        positions.append("5,0,300,0")
        at_a = ["0,103", "1,103", "100,3", "100,201", "101,2", "200,102"]
    write("network.txt", *network)
    write("mapPosition.txt", *positions)
    write("unsignalizedIntersection.txt", "1", "2")
    (root / "intersection").mkdir()
    write("intersection/000001.txt", *at_a)
    if right:
        write("intersection/000002.txt", "0,201", "1,101", "1,201", "100,3",
              "100,201", "200,2", "200,3", "200,101")
    else:
        write("intersection/000002.txt", "0,101", "0,201", "1,101", "100,2",
              "100,3", "100,201", "200,2", "200,101")
    write("init.txt", "NUM_THREAD=1", f"RESULT_RUN_INFO_FILE={os.devnull}",
          "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
          "FLAG_VERBOSE=true", f"THRESHOLD_VEHICLE_LANESHIFT={threshold}")
    write("fixedGenerateTable.txt", f"1000,0,{goal},{family},0")
    if family == "8-1":
        write("csList.txt", "")
        write("vehicleFamily.txt", "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8")


class LanePreparation(unittest.TestCase):
    def run_trip(self, side, span, family, seed, threshold, goal=4, fallback=False):
        x, length = span
        with self.subTest(side=side, gap=length, family=family, seed=seed, threshold=threshold,
                          goal=goal, fallback=fallback), tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            prepare(root, side, x, family, threshold, goal, fallback)
            args = [EXE, "-d", root.as_posix() + "/", "-r", str(seed), "-t", "75000",
                    "-s", "-m", "-g", "-L", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
            if family == "8-1":
                args.append("--gen-ev")
            proc = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, errors="replace",
                                  env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
            self.assertEqual(proc.returncode, 0, proc.stdout[-1600:])
            result = root / "result"
            if not fallback:
                shape = (result / "linkShape.txt").read_text().splitlines()
                i = shape.index("000001000002")
                self.assertAlmostEqual(float(shape[i + 6].split(",")[0])
                                       - float(shape[i + 5].split(",")[0]), length)
            with (result / "routeObservations.csv").open(encoding="utf-8-sig", newline="") as f:
                observations = list(csv.DictReader(f))
            self.assertEqual(len(observations), 1, observations)
            row = observations[0]
            self.assertEqual(row["vehicle_type"], family)
            self.assertEqual(row["status"], "exited", row)
            for key in ("requested_goal", "final_goal", "actual_exit"):
                self.assertEqual(row[key], f"{goal:06d}", (key, row))
            for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                self.assertEqual(row[key], "0", (key, row))
            # A late change may still be in progress at B in the boundary test.
            if threshold == 50:
                self.assertNotIn("enters intersection while lane changing", proc.stdout)

    def test_turns(self):
        # With 50 m, the turn must be prepared before A. With 10 m, all
        # three links allow postponement until after A, even the shortest.
        threshold = 50 if CASE == "lookahead" else 10
        seeds = (1, 2, 131, 132) if CASE == "lookahead" else (1, 2)
        for params in itertools.product(("right", "left"), SPANS, ("2-1", "8-1"), seeds):
            self.run_trip(*params, threshold)

    def test_controls(self):
        if CASE == "lookahead":
            for seed in (1, 2):
                # Both lanes are exact matches for a straight trip.
                self.run_trip("right", SPANS[0], "2-1", seed, 50, goal=3)
                # Neither lane is an exact match for the downstream turn.
                self.run_trip("right", SPANS[-1], "2-1", seed, 50, fallback=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("solver", type=Path)
    parser.add_argument("--case", choices=["lookahead", "boundary"], required=True)
    options = parser.parse_args()
    EXE = str(options.solver.resolve())
    CASE = options.case
    unittest.main(argv=[__file__])
