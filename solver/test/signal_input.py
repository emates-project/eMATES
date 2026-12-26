"""Timed Data1 regressions for signal input and displayed aspects."""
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
    def simulate(self, timing, table, *, error=None, expected=ALTERNATING):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp) / "Data1"
            shutil.copytree(DATA, case)
            (case / "signals/default.msf").write_text(timing + "\n")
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
                          if row.startswith("000000000001,")]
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


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
