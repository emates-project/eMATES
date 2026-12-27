"""Exercise progress cadence, controlled interruption and the unmodified output paths."""

import gzip
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"


class RunInfoTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def run_case(self, name, end, *settings, trace=False, detailed=False,
                 fail_at=None, expected=0):
        folder = self.root / name
        folder.mkdir()
        for file in ("network.txt", "mapPosition.txt"):
            shutil.copy(DATA / file, folder)
        shutil.copytree(DATA / "signals", folder / "signals")
        (folder / "init.txt").write_text("\n".join(("NUM_THREAD=1", *settings)) + "\n")
        (folder / "fixedGenerateTable.txt").write_text(f"{fail_at or 1000},1,3,2-1,0\n")
        if fail_at:
            (folder / "trafficControlSection.txt").write_text("1,0,-,2-1\n")
        if detailed:
            (folder / "trafficCounter.txt").write_text("1,1,0,20,1000\n")
        result = subprocess.run(
            [DRIVER if trace else EXE, "-d", str(folder) + "/", "-r", "1", "-t", str(end),
             "-S" if detailed else "-s", "-M" if detailed else "-m", "-L",
             "--no-generate-random-vehicle", "--no-cache-routing-read", "--no-cache-routing-write"],
            cwd=folder, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            timeout=30, env=dict(os.environ, OMP_NUM_THREADS="1",
                                 EMATES_TEST_INJECTION="observe_progress"))
        self.assertEqual(result.returncode, expected, result.stdout[-1500:])
        return folder / "result", result.stdout

    def test_last_published_step(self):
        for end in (5000, 23100, 60000):
            folder, log = self.run_case(str(end), end, "RUN_INFO_INTERVAL_MS=10000", trace=True)
            self.assertEqual((folder / "runInfo.txt").read_text(), f"{end // 100}\n100\n")
            expected = list(range(100, end // 100, 100))
            self.assertEqual([int(n) for n in re.findall(r"PUBLISHED_STEP (\d+)", log)], expected)

    def test_crossings_and_unchanged_results(self):
        reference = None
        for name, settings, steps in (
            ("default", (), list(range(1, 30))),
            ("zero", ("RUN_INFO_INTERVAL_MS=0",), list(range(1, 30))),
            ("crossed", ("RUN_INFO_INTERVAL_MS=250",), [3, 5, 8, 10, 13, 15, 18, 20, 23, 25, 28]),
            ("short", ("RUN_INFO_INTERVAL_MS=25",), list(range(1, 30))),
            ("off", ("FLAG_OUTPUT_RUN_INFO=false",), []),
        ):
            with self.subTest(name=name):
                folder, log = self.run_case(name, 3000, *settings, trace=True, detailed=True)
                self.assertEqual([int(n) for n in re.findall(r"PUBLISHED_STEP (\d+)", log)], steps)
                info = folder / "runInfo.txt"
                if name == "off":
                    self.assertFalse(info.exists())
                else:
                    self.assertEqual(info.read_text(), "30\n100\n")
                rng = re.findall(r"RNG [^\n]+", log)
                self.assertTrue(rng)
                outputs = {}
                for path in folder.rglob("*"):
                    if path.is_file() and path != info:
                        data = path.read_bytes()
                        outputs[path.relative_to(folder).as_posix()] = (
                            gzip.decompress(data) if path.suffix == ".gz" else data)
                for prefix in ("timeline/vehicle/", "timeline/signal/", "inst/trcs", "vehicleTrip.txt"):
                    self.assertTrue(any(key.startswith(prefix) and outputs[key] for key in outputs))
                if reference is None:
                    reference = outputs, rng
                self.assertEqual((outputs, rng), reference)

    def test_failed_step_is_not_published(self):
        for fail_at in (100, 1000):
            folder, log = self.run_case(str(fail_at), 5000, "FLAG_STRICT_ROUTING=true",
                                        "RUN_INFO_INTERVAL_MS=700", fail_at=fail_at, expected=1)
            self.assertIn("strict routing stopped", log)
            info = folder / "runInfo.txt"
            if fail_at == 100:
                self.assertFalse(info.exists())
            else:
                self.assertEqual(info.read_text(), "9\n100\n")

    def test_reused_path_and_repeated_loops(self):
        info = self.root / "progress.txt"
        for end in (1200, 300):
            _, log = self.run_case(str(end), end, "RESULT_RUN_INFO_FILE=../progress.txt",
                                   "RUN_INFO_INTERVAL_MS=500", trace=True)
            self.assertEqual(info.read_text(), f"{end // 100}\n100\n")
            self.assertEqual(re.findall(r"PUBLISHED_STEP (\d+)", log), ["5", "10"] if end == 1200 else [])
        folder, _ = self.run_case("loops", 1100, "NUM_LOOPS=2", "RUN_INFO_INTERVAL_MS=500")
        for directory in (folder, folder.parent / "result2"):
            self.assertEqual((directory / "runInfo.txt").read_text(), "11\n100\n")

    def test_invalid_intervals(self):
        for value in ("-1", "0.25", "nan", "150ms", "4294967296"):
            folder, log = self.run_case(value, 500, f"RUN_INFO_INTERVAL_MS={value}", expected=1)
            self.assertIn("RUN_INFO_INTERVAL_MS", log)
            self.assertFalse((folder / "runInfo.txt").exists())


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
