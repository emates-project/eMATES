"""Check directed lnfd analysis against real monitor output and a pairwise oracle."""
import csv
import io
from pathlib import Path
import random
import re
import shlex
import subprocess
import sys
import tempfile
import unittest

from traffic_counter import simulate


MANUAL = Path(__file__).resolve().parents[2] / "doc" / "manual"
ANALYZER = MANUAL / "analyze_lanes.py"


def link(path, start, end, visits):
    a, b = sorted((start, end))
    with path.open("w", encoding="utf-8") as f:
        print(f"#section[{a:06d}{b:06d}], is_up({int(start < end)})", file=f)
        for car, entry, exit_ms, lane in visits:
            print(f"{exit_ms},{lane:08d},{car:06d},2-1,000001,000003,{exit_ms-entry},0,0", file=f)
    return path


class LanePassages(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.approach = self.root / "lnfd000001.txt"

    def analyze(self, *opts, error=None):
        proc = subprocess.run([sys.executable, "-B", str(ANALYZER), self.approach, *opts],
                              cwd=self.root, capture_output=True, text=True, timeout=15)
        if error:
            self.assertEqual(proc.returncode, 2)
            self.assertIn(error, proc.stderr)
            self.assertFalse(proc.stdout)
        else:
            self.assertEqual(proc.returncode, 0, proc.stderr)
            return list(csv.DictReader(io.StringIO(proc.stdout)))

    def test_manual_with_solver(self):
        vehicles = "1000,1,3,20,0\n10000,1,2,20,0\n30000,1,3,20,0\n"
        monitors = "1,1,0\n2,0,2\n3,0,3\n"
        for mode in ("enabled", "disabled"):
            case = self.root / mode
            case.mkdir()
            (case / "linkFlowMonitor.txt").write_text(monitors)
            result = simulate(case, vehicles, "", "-M" if mode == "enabled" else "-m",
                              duration=100000, exe=EXE, settings="FLAG_OUTPUT_RUN_INFO=false\n")
            self.assertEqual(result.returncode, 0, result.stdout[-1500:])
        active, off = (self.root / mode / "result" for mode in ("enabled", "disabled"))
        self.assertEqual((active / "vehicleTrip.txt").read_bytes(),
                         (off / "vehicleTrip.txt").read_bytes())
        self.approach = off / "inst/lnfd000001.txt"
        self.assertEqual(self.analyze(), [])

        page = (MANUAL / "outputs.md").read_text(encoding="utf-8")
        block, = re.findall(r"^```sh\n(.*?)^```$", page, re.M | re.S)
        results = []
        for line in block.strip().splitlines():
            command = shlex.split(line)
            self.assertEqual(command[:3], ["python3", "-B", "doc/manual/analyze_lanes.py"])
            raw = subprocess.check_output([sys.executable, "-B", str(ANALYZER), *command[3:]],
                                          cwd=active.parent, text=True)
            results.append(list(csv.DictReader(io.StringIO(raw))))
        summary, passages = results
        self.assertEqual(sum(int(r["discharged"]) for r in summary), 3)
        self.assertEqual({(r["from_id"], r["via_id"]) for r in passages}, {("000001", "000000")})
        self.assertEqual(sorted((int(r["entry_ms"]), r["to_id"]) for r in passages),
                         [(1000, "000003"), (10000, "000002"), (30000, "000003")])

    def test_carry_and_strict_ties(self):
        # One long traversal stays through [10,20). Same-time entries and
        # departures do not invert. The final pass of 1 is a separate visit.
        visits = [(1, 0, 30, 1), (2, 10, 19, 1), (3, 10, 15, 1),
                  (4, 12, 19, 1), (5, 12, 20, 2), (1, 40, 50, 1)]
        link(self.approach, 1, 0, visits)
        summary = self.analyze("--window-ms", "10", "--start-ms", "10", "--end-ms", "25")
        self.assertEqual(len(summary), 4)
        self.assertEqual([summary[0][k] for k in ("start_ms", "end_ms", "at_start", "entered",
                                                  "discharged", "at_end", "retained",
                                                  "inverted_pairs", "max_inversions")],
                         ["10", "20", "1", "3", "3", "1", "1", "3", "1"])
        self.assertEqual(summary[1]["retained"], "1")
        self.assertEqual(summary[1]["end_ms"], "25")
        self.assertEqual(summary[2]["discharged"], "0")
        self.assertEqual(summary[3]["discharged"], "1")
        details = self.analyze("--details")
        self.assertEqual(len(details), 6)
        self.assertEqual(sum(int(r["earlier_exiting_later"]) for r in details), 3)
        self.assertTrue(all(not r["to_id"] for r in details))

    def test_movements_and_repeat_visits(self):
        link(self.approach, 1, 0, [(1, 5, 10, 1), (2, 6, 9, 1), (3, 7, 8, 1), (1, 30, 50, 1)])
        x = link(self.root / "x", 0, 2, [(1, 13, 18, 1), (3, 10, 27, 1)])
        y = link(self.root / "y", 0, 3, [(1, 50, 72, 2), (2, 11, 38, 1)])
        details = self.analyze("--details", "--outgoing", y, x)
        self.assertEqual(sorted((int(r["exit_ms"]), int(r["to_id"]), int(r["earlier_exiting_later"]))
                                for r in details), [(8, 2, 1), (9, 3, 0), (10, 2, 0), (50, 3, 0)])
        self.analyze("--outgoing", x, error="missing outgoing")
        self.analyze("--outgoing", x, x, error="distinct outgoing")
        link(y, 3, 0, [])
        self.analyze("--outgoing", x, y, error="outgoing link from")
        link(y, 0, 3, [(1, 13, 19, 1)])
        self.analyze("--outgoing", x, y, error="ambiguous outgoing")

    def test_inversions_against_pairwise_counts(self):
        rng = random.Random(7)
        visits = [(i, rng.randrange(50), rng.randrange(50, 100), rng.randrange(3)) for i in range(500)]
        link(self.approach, 0, 3, visits)
        actual = self.analyze("--details")
        expected = {i: sum(a < e and b > t and k == lane for _, a, b, k in visits)
                    for i, e, t, lane in visits}
        self.assertEqual({int(r["vehicle_id"]): int(r["earlier_exiting_later"]) for r in actual}, expected)

    def test_invalid(self):
        link(self.approach, 1, 0, [(1, 0, 30, 1), (1, 5, 25, 1)])
        self.analyze(error="overlapping")
        link(self.approach, 1, 0, [(1, -1, 30, 1)])
        self.analyze(error="negative entry")
        self.approach.write_text("#section[000000000001], is_up(1)\n0,1,0,0\n")
        self.analyze(error="lnfd passage")
        self.analyze("--window-ms", "0", error="positive window")
        self.analyze("--start-ms", "10", "--end-ms", "10", error="start < end")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
