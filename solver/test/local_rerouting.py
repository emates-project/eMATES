"""Run with python3 solver/test/local_rerouting.py build/solver/local-rerouting-driver."""

from collections import namedtuple
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from unintended_terminal import prepare_branch


Step = namedtuple("Step", "time start section shifting reasons executed global_searches")
ELAPSED, ABSOLUTE = 1, 2


class LocalReroutingTest(unittest.TestCase):
    def observe(self, family, start, unit, changing=False):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            # The first 400 m approach has no junction within the 22 s sample.
            # The turn case needs a lane change on the second section.
            goal = 4 if changing else 3
            # Allow the slow shift to start before the 31 s periodic tick
            # without triggering mandatory approach braking on a short link.
            prepare_branch(root, 120 if changing else 58)
            (root / "init.txt").write_text("NUM_THREAD=1\nTHRESHOLD_VEHICLE_LANESHIFT=10\n")
            if family == "8-1":
                (root / "csList.txt").write_text("")
                (root / "vehicleFamily.txt").write_text(
                    "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n")
            (root / "fixedGenerateTable.txt").write_text(f"{start},0,{goal},{family},0\n")
            with (root / "init.txt").open("a") as settings:
                if os.name == "posix":
                    settings.write("RESULT_RUN_INFO_FILE=/dev/null\n")
                if changing:
                    settings.write("ERROR_VELOCITY=3\n")
            end = 32000 if changing else 22000
            args = [DRIVER, "-d", root.as_posix() + "/", "-r", "1", "-t", str(end + unit),
                    "-s", "-m", "-g", "-L", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
            if family == "8-1":
                args.append("--gen-ev")
            result = subprocess.run(
                args, cwd=root, timeout=45, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, errors="replace", env=dict(os.environ, OMP_NUM_THREADS="1",
                    OMP_WAIT_POLICY="PASSIVE", EMATES_TEST_STEP_MS=str(unit)))
            self.assertEqual(result.returncode, 0, result.stdout[-1800:])
            steps = [Step(*map(int, line.split()[1:])) for line in result.stdout.splitlines()
                     if line.startswith("LOCAL_STEP ")]
            self.assertEqual([s.time for s in steps], list(range(start, end + 1, unit)))
            self.assertEqual({s.start for s in steps}, {start})
            self.assertEqual({s.global_searches for s in steps}, {0})
            return steps

    def test_request_masks_and_execution(self):
        # A departure at 1 s separates the clocks. At 5 s the requests
        # coincide on 10 s and 20 s, with exactly one search at each tick.
        schedules = {
            1000: {6000: ELAPSED, 10000: ABSOLUTE, 11000: ELAPSED,
                   16000: ELAPSED, 20000: ABSOLUTE, 21000: ELAPSED},
            5000: {10000: ELAPSED | ABSOLUTE, 15000: ELAPSED, 20000: ELAPSED | ABSOLUTE},
        }
        for family in ("2-1", "8-1"):
            for start, expected in schedules.items():
                for unit in (100, 200):
                    with self.subTest(family=family, start=start, unit=unit):
                        steps = self.observe(family, start, unit)
                        self.assertTrue(all(s.section and not s.shifting for s in steps))
                        self.assertEqual({s.time: s.reasons for s in steps if s.reasons}, expected)
                        self.assertEqual({s.time: s.executed for s in steps if s.executed},
                                         {time: 1 for time in expected})

    def test_active_lane_change(self):
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                steps = self.observe(family, 1000, 100, changing=True)
                active = [s for s in steps if s.shifting]
                self.assertTrue(active)
                # Section entry builds the old lane's route. Starting the
                # shift on the next step must rebuild it for the new lane (#288).
                self.assertLess(active[0].time, 31000)
                first = steps.index(active[0])
                self.assertGreaterEqual(first, 2)
                self.assertFalse(steps[first - 2].section)
                entry, shift = steps[first - 1:first + 1]
                self.assertTrue(entry.section and shift.section)
                self.assertFalse(entry.shifting)
                self.assertEqual((entry.executed, shift.executed), (1, 1))
                self.assertEqual((entry.reasons, shift.reasons), (0, 0))
                # The 31 s periodic tick inside the shift is suppressed.
                self.assertIn(31000, [s.time for s in active])
                self.assertTrue(all(not s.reasons and not s.executed for s in active[1:]))


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
