"""Cross a fork on the two-lane fixture used for lane lookahead."""

import csv
import itertools
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

from lane_preparation import prepare, SPANS


class LaneBoundaryTest(unittest.TestCase):
    def cross(self, side, family, *, speed=None, elevation=0, arrow=None, goal=4, late=False,
              positions=False, whole=False, decision=None):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare(case, side, SPANS[0][0], family, 10, goal, False)
            with (case / "init.txt").open("a") as settings:
                if decision:
                    settings.write("FLAG_OUTPUT_EV_LINK_ENERGY=true\n")
                    if decision == "shortfall":
                        settings.write("EV_ROUTING_RESERVE_SOC=0.199999\n")
                if speed:
                    settings.write(f"ERROR_VELOCITY={speed}\n")
                if late:
                    settings.write("FLAG_STRICT_ROUTING=true\nFLAG_TRACE_LANE_LOOKAHEAD=true\n")
                    (case / "trafficControlIntersection.txt").write_text(f"1,2,3,-,{family}\n")
            if elevation:
                position_file = case / "mapPosition.txt"
                rows = [s.rsplit(",", 1)[0] + f",{elevation}"
                        for s in position_file.read_text().splitlines()]
                position_file.write_text("\n".join(rows) + "\n")
            if arrow:
                # The approach to A is straight. The red light at B allows
                # only the indicated movement until 45 s.
                (case / "unsignalizedIntersection.txt").write_text("1\n")
                signals = case / "signals"
                signals.mkdir()
                (signals / "000002.msf").write_text("0 86400000 120000 45000 75000\n")
                (signals / "000002.msa").write_text(
                    f"2\n2 {arrow} 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
            # Detect both the approach and the actual exit, including the
            # short distance carried over at a lane boundary (#75).
            (case / "trafficCounter.txt").write_text(
                "1,1,2,-0.01,10000\n2,2,3,0.01,10000\n3,2,4,0.01,10000\n")
            seed = 1 if side == "right" else 2
            args = [DRIVER, "-d", tmp + "/", "-r", str(seed), "-t", "75000", "-s", "-L",
                    "--output-monitor-d", "--no-output-monitor-s", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
            if family == "8-1":
                args.append("--gen-ev")
            env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE")
            if late:
                env["EMATES_TEST_LATE_CHANGE"] = "1"
            if decision:
                env["EMATES_TEST_WHOLE_TURN"] = decision
            if whole:
                env["EMATES_TEST_WHOLE_SECTION"] = "1"
            if positions:
                env["EMATES_TEST_SECTION_POSITIONS"] = "1"
            proc = subprocess.run(args, cwd=case, timeout=60, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, errors="replace", env=env)
            self.assertEqual(proc.returncode, 0, proc.stdout[-1600:])
            if decision:
                return
            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as f:
                row, = csv.DictReader(f)
            self.assertEqual((row["status"], row["actual_exit"]), ("exited", f"{goal:06d}"))
            for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                self.assertEqual(row[key], "0", row)
            entry = int(re.search(r"ENTER (\d+)", proc.stdout)[1])
            for sensor, expected in ((1, True), (2, goal == 3), (3, goal == 4)):
                lines = (result / "inst" / f"trcd{sensor:06d}.txt").read_text().splitlines()
                passed = [int(s.split(",")[0]) for s in lines if s and not s.startswith("#")]
                self.assertEqual(len(passed), int(expected), (sensor, passed))
                if whole and sensor == 1:
                    self.assertEqual(passed[0], entry)
                elif sensor == 1:
                    self.assertLessEqual(passed[0], entry)
                elif expected:
                    self.assertGreaterEqual(passed[0], entry)
            active = re.findall(r"APPROACH \d+ \d+ \d+ ([01])", proc.stdout)
            self.assertEqual(bool(active), not whole)
            warnings = proc.stdout.count("enters intersection while lane changing")
            if late:
                shifts = re.findall(r"lane_shift event=(\w+)", proc.stdout)
                self.assertEqual(shifts, ["start", "finish"])
            return entry, active, warnings

    def test_completion_timing(self):
        for side, family in itertools.product(("right", "left"), ("2-1", "8-1")):
            # All three shifts must complete. The driver also checks the
            # selected connector, lane registration and inactive state at B.
            for speed, elevation in ((None, 0), (19, 20), (30, -20)):
                with self.subTest(side=side, family=family, speed=speed, elevation=elevation):
                    _, states, count = self.cross(side, family, speed=speed, elevation=elevation)
                    self.assertIn("1", states)
                    self.assertEqual(count, 0)
                    if speed == 30:
                        self.assertEqual(states[-1], "0")

    def test_downstream_arrow(self):
        for side, family in itertools.product(("right", "left"), ("2-1", "8-1")):
            for arrow in (1, 3 if side == "right" else 2):
                with self.subTest(side=side, family=family, arrow=arrow):
                    entry, _, _ = self.cross(side, family, arrow=arrow)
                    self.assertEqual(entry >= 45000, arrow == 1)

    def test_last_step_change(self):
        # The initially straight movement is forbidden. Even though the old
        # speed would cross B in this step, the new approach must be observed.
        for side, family in itertools.product(("right", "left"), ("2-1", "8-1")):
            with self.subTest(side=side, family=family):
                # Synthetic one-tick lateral motion. At the injected 2 cm
                # this is the only permitted change before a forward step.
                _, states, warnings = self.cross(side, family, speed=130, late=True)
                self.assertNotIn("1", states)
                self.assertEqual(warnings, 0)

    def test_straight(self):
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                _, states, count = self.cross("right", family, goal=3)
                self.assertNotIn("1", states)
                self.assertEqual(count, 0)

    def test_decision_after_trigger(self):
        for outcome in ("direct", "shortfall"):
            with self.subTest(outcome=outcome):
                self.cross("right", "8-1", goal=3, decision=outcome)

    def test_whole_section(self):
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                self.cross("right", family, goal=3, whole=True)

    def test_section_positions(self):
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                self.cross("right", family, goal=3, positions=True)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
