"""Timed signal input and aspect regressions on Data1 and Data2."""
import gzip
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
GREEN, YELLOW = (DATA / "signals/defaultInter4.msa").read_text().splitlines()[1:3]
CONTROL = "0 60000 200 100 100"
ALTERNATING = [16, 32] * 5


def aspects(*rows):
    return "\n".join([str(len(rows)), *rows])


class SignalInputTest(unittest.TestCase):
    def simulate(self, timing=None, table=None, *, error=None, expected=ALTERNATING,
                 source=DATA, direction="000000000001"):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp) / source.name
            shutil.copytree(source, case)
            if timing is not None:
                (case / "signals/default.msf").write_text(timing + "\n")
            if table is not None:
                (case / "signals/defaultInter4.msa").write_text(table + "\n")
            args = [EXE, "-d", str(case) + "/", "-r", "1", "-c", "1",
                    "-t", "1000", "-s", "--output-timeline-signal-d",
                    "--no-generate-random-vehicle"]
            result = subprocess.run(args, cwd=case, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=10,
                                    encoding="utf-8", errors="replace")
            log = result.stdout
            frames = case / "result/timeline/signal/000/000"
            if error:
                self.assertEqual(result.returncode, 1, log[-2000:])
                self.assertIn(error, log)
                self.assertNotIn("Time: 1 [s]", log)
                self.assertFalse(list(frames.glob("*.txt*")))
                return
            self.assertEqual(result.returncode, 0, log[-2000:])
            for ms, color in enumerate(expected, 1):
                path = frames / f"{ms * 100:04d}.txt"
                if path.is_file():
                    text = path.read_text()
                else:
                    with gzip.open(str(path) + ".gz", "rt") as stream:
                        text = stream.read()
                values = [int(row.split(",")[1]) for row in text.splitlines()
                          if row.startswith(direction + ",")]
                self.assertEqual(values, [color], path)

    def test_valid_splits(self):
        self.simulate("0 60000 100 100", aspects(GREEN), expected=[32] * 10)
        self.simulate(CONTROL, aspects(GREEN, YELLOW))
        # Skip leading, adjacent and trailing zeroes across cycle boundaries.
        self.simulate("# mixed\n\n0\t60000 200 0 100 0 0 100 0 # ms",
                      aspects(YELLOW, GREEN, GREEN, GREEN, YELLOW, GREEN))

    def test_invalid_timing(self):
        for row, reason in [
            ("0 60000 0 0", "cycle must be positive"),
            ("0 60000 100 0 0", "split sum"),
            ("0 60000 100", "expected begin"),
            ("0 60000", "expected begin"),
            ("0 60000 100 200", "split sum"),
            ("0 60000 100 4294967295 101", "split sum"),
            ("0 60000 100 100x", "invalid time"),
            ("0 60000 -1 100", "invalid time"),
            ("0 60000 4294967296 0", "invalid time"),
            ("", "missing timing plan"),
        ]:
            with self.subTest(row=row):
                line = 3 if row else 4
                self.simulate("# timing\n\n" + row, aspects(GREEN),
                              error=f"default.msf:{line}: signal[000000]: {reason}")

    def test_valid_aspects(self):
        self.simulate("0 400 200 100 100\n400 60000 200 100 100",
                      f"# shared\n2 # count\n{GREEN}\n\n{YELLOW} # end")
        # All eight arrow codes, plus flashing vehicle and pedestrian states.
        self.simulate(CONTROL, aspects("1 0 0 4 1 1 5 2 3 2 3 2",
                                       "3 0 2 2 12 2 2 13 2 2 23 2"))
        self.simulate(CONTROL, aspects(GREEN, YELLOW[:-3] + "123 2"))
        # Nine directions, including the all-red row in the shipped table.
        self.simulate(source=DATA.parent / "Data2", direction="000009000003",
                      expected=[32] * 10)

    def test_invalid_aspects(self):
        for table, line, reason in [
            ("", 2, "missing aspect count"),
            ("0", 1, "invalid aspect count"),
            ("2 1", 1, "invalid aspect count"),
            ("x", 1, "invalid aspect count"),
            ("4294967296", 1, "invalid aspect count"),
            (aspects(GREEN), 1, "aspect count 1 differs from split count 2"),
            (aspects(GREEN, YELLOW, GREEN), 1, "aspect count 3 differs from split count 2"),
            ("2\n" + GREEN, 3, "missing aspect row 2"),
            (aspects(GREEN, YELLOW) + "\n" + GREEN, 4, "extra aspect row"),
            (aspects(GREEN[:-2], YELLOW), 2, "expected 12 columns, got 11"),
            (aspects(GREEN, YELLOW + " 1"), 3, "expected 12 columns, got 13"),
            (aspects(GREEN, "x" + YELLOW[1:]), 3, "invalid lamp code 'x'"),
            ("# table\n\n" + aspects(GREEN, "0" + YELLOW[1:]), 5, "invalid lamp code '0'"),
            (aspects(GREEN, "6" + YELLOW[1:]), 3, "invalid lamp code '6'"),
            (aspects(GREEN, "3 11" + YELLOW[3:]), 3, "invalid lamp code '11'"),
            (aspects(GREEN, "3 90" + YELLOW[3:]), 3, "invalid lamp code '90'"),
            (aspects(GREEN, YELLOW[:-1] + "4"), 3, "invalid lamp code '4'"),
            (aspects(GREEN, YELLOW[:-1] + "-1"), 3, "invalid lamp code '-1'"),
        ]:
            with self.subTest(table=table):
                self.simulate(CONTROL, table, error=(
                    f"defaultInter4.msa:{line}: signal[000000]: "
                    f"plan 0 [0, 60000) ms: {reason}"))

    def test_mismatched_plans(self):
        self.simulate("0 400 200 100 100\n400 60000 100 100", aspects(GREEN, YELLOW),
                      error="defaultInter4.msa:1: signal[000000]: "
                            "plan 1 [400, 60000) ms: aspect count 2 differs from split count 1")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
