"""Measure section 0–1 from both ends and run the normal batch loop."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from traffic_counter import DATA


class AutoSidewalkTest(unittest.TestCase):
    def check_widths(self, threshold, right, left, counts=(5, 5), *, explicit=False):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            network = case / "network.txt"
            if counts == (2, 3):
                network.write_text("0,11,1\n1,2112,0,2\n2,21,1\n")
                (case / "mapPosition.txt").write_text("0,0,0\n1,200,0\n2,400,0\n")
                (case / "unsignalizedIntersection.txt").write_text("1\n")
            else:
                shutil.copytree(DATA, case, dirs_exist_ok=True)
                if counts == (5, 4):
                    network.write_text(network.read_text().replace("1,32,0", "1,22,0"))
            if explicit:
                (case / "sectionStruct.txt").write_text("1,0,3.5,1,0.75,1.25,0\n")
            (case / "init.txt").write_text(
                f"NUM_THREAD=1\nAUTO_SIDEWALK_SECTION_LANE={threshold}\n"
                + ("DEFAULT_SIDEWALK_WIDTH=2.25\n" if counts == (2, 3) else ""))
            proc = subprocess.run(
                [DRIVER, "-d", tmp + "/", "-r", "1", "-t", "1000", "-s",
                 "--no-generate-random-vehicle"], cwd=case, timeout=20,
                env=dict(os.environ, OMP_NUM_THREADS="1"), text=True,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            self.assertEqual(proc.returncode, 0, proc.stdout[-1500:])
            lines = [s for s in proc.stdout.splitlines() if s.startswith("SIDEWALKS ")]
            self.assertEqual(len(lines), 1, proc.stdout[-1500:])
            self.assertEqual(list(map(float, lines[0].split()[1:])),
                             [counts[0], right, left, counts[1], left, right])

    def test_threshold(self):
        for threshold, width in ((-1, 0), (0, 5), (2, 5), (6, 0)):
            with self.subTest(threshold=threshold):
                self.check_widths(threshold, width, width)

    def test_either_end_reaches_threshold(self):
        self.check_widths(5, 5, 5, (5, 4))
        self.check_widths(3, 2.25, 2.25, (2, 3))

    def test_explicit_widths(self):
        for threshold in (-1, 2):
            with self.subTest(threshold=threshold):
                self.check_widths(threshold, 0.75, 1.25, explicit=True)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
