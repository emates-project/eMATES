"""Reject crossed section borders and reversed lanes before simulation."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


class SectionGeometryTest(unittest.TestCase):
    def simulate(self, x, y, lanes=("11", "1111", "11"), *, invalid=False):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            files = {
                "network": f"0,{lanes[0]},1\n1,{lanes[1]},0,2\n2,{lanes[2]},1",
                "mapPosition": f"0,-200,0,0\n1,0,0,0\n2,{x},{y},0",
                "unsignalizedIntersection": "1",
                "init": "NUM_THREAD=1",
            }
            for name, content in files.items():
                (case / (name + ".txt")).write_text(content + "\n", encoding="ascii")
            result = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-t", "1000", "-s", "-m", "-L",
                 "--no-generate-random-vehicle", "--no-cache-routing-read",
                 "--no-cache-routing-write"], cwd=case, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, timeout=12, encoding="utf-8", errors="replace")
            log = result.stdout
            self.assertEqual(result.returncode, int(invalid), log[-1800:])
            if invalid:
                self.assertNotIn("Time: 1 [s]", log)
                self.assertIn("section[000001000002]", log)
            else:
                self.assertIn("Time: 1 [s]", log)
            return log

    def lane_metrics(self, log, count):
        rows = re.findall(r"lane\[(\d+)\] (000001->000002|000002->000001) "
                          r"begin=.*? end=.*? length_m=([\d.eE+-]+) projection_m=([\d.eE+-]+)", log)
        self.assertEqual(len(rows), count, log[-1800:])
        self.assertCountEqual([r[1] for r in rows],
                              ["000001->000002", "000002->000001"] * (count // 2))
        return {(lane, direction): (float(length), float(projection))
                for lane, direction, length, projection in rows}

    def test_crossed_borders_and_reversed_lane(self):
        log = self.simulate(3, 3, invalid=True)
        self.assertIn("crossing end borders", log)
        metrics = self.lane_metrics(log, 2)
        length, projection = metrics["00010100", "000001->000002"]
        self.assertAlmostEqual(length, 0.66, delta=0.01)
        self.assertAlmostEqual(projection, -0.66, delta=0.01)

    def test_straight_reversal(self):
        log = self.simulate(3, 0, invalid=True)
        for length, projection in self.lane_metrics(log, 2).values():
            self.assertAlmostEqual(length, 1.0)
            self.assertAlmostEqual(projection, -1.0)

    def test_crossed_borders_despite_forward_lanes(self):
        log = self.simulate(5, 5, ("22", "2222", "22"), invalid=True)
        self.assertIn("crossing end borders", log)
        metrics = self.lane_metrics(log, 4)
        self.assertEqual(len(metrics), 4)
        for _, projection in metrics.values():
            self.assertGreater(projection, 0.0)

    def test_border_precision(self):
        self.assertIn("coincident end borders", self.simulate(4, 0, invalid=True))
        self.assertIn("possibly touching end borders", self.simulate(4.000000001, 0))

    def test_valid_short_and_widened_sections(self):
        self.simulate(8, 8)
        self.simulate(5, 0)
        self.simulate(100, 0, ("11", "2112", "21"))


if __name__ == "__main__":
    EXE = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
