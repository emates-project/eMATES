"""Check batch failure propagation and the separate GUI inspection path."""
import errno
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

from input_validation import DISCONNECTED, EXAMPLES


def setup(case):
    for name in ("network", "mapPosition"):
        shutil.copy(EXAMPLES / "Data1" / (name + ".txt"), case)
    for key, value in DISCONNECTED.items():
        (case / ("bad_" + key + ".txt")).write_text(value + "\n")
    (case / "fixedGenerateTable.txt").touch()
    return ["-d", str(case) + "/", "-r", "1", "-s", "-m", "--no-generate-random-vehicle",
            "--no-cache-routing-read", "--no-cache-routing-write"]


NORMAL = "NUM_THREAD=1\nNUM_LOOPS=3\nFLAG_INPUT_SIGNAL=false\n"
INVALID = (NORMAL + "MAP_NETWORK_FILE=bad_network.txt\nMAP_POSITION_FILE=bad_mapPosition.txt\n"
           "UNSIGNALIZED_INTERSECTION_FILE=bad_unsignalizedIntersection.txt\n")


def feed_loop(path, proc, last):
    # Each loop opens init.txt anew. Wait for the reader before replacing
    # its FIFO. The solver cannot start the next loop until this one gets EOF.
    deadline = time.monotonic() + 10
    while True:
        try:
            fd = os.open(path, os.O_WRONLY | os.O_NONBLOCK)
            break
        except OSError as exc:
            if exc.errno != errno.ENXIO or proc.poll() is not None or time.monotonic() >= deadline:
                raise
            time.sleep(0.01)
    with os.fdopen(fd, "w") as stream:
        path.unlink()
        if last:
            # A subsequent run would succeed. The first failure must stop it.
            path.write_text(NORMAL)
            stream.write(INVALID)
        else:
            os.mkfifo(path)
            stream.write(NORMAL)


class BatchStatus(unittest.TestCase):
    @unittest.skipUnless(hasattr(os, "mkfifo"), "per-loop configuration requires POSIX FIFOs")
    def test_first_middle_and_last_failure(self):
        for failed in (1, 2, 3):
            with self.subTest(failed=failed), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                args = [EXE, *setup(case), "-t", "1000"]
                path = case / "init.txt"
                os.mkfifo(path)
                with tempfile.TemporaryFile() as output:
                    with subprocess.Popen(args, cwd=case, stdout=output, stderr=subprocess.STDOUT) as proc:
                        try:
                            for i in range(1, failed + 1):
                                feed_loop(path, proc, i == failed)
                            code = proc.wait(timeout=10)
                        finally:
                            if proc.poll() is None:
                                proc.kill()
                    output.seek(0)
                    log = output.read().decode(errors="replace")
                self.assertEqual(code, 1, log[-1500:])
                self.assertIn("lane connectivity error occurred - cannot run simulation", log)
                self.assertEqual(re.findall(r"Simulation failed in loop (\d+)", log), [str(failed)])
                self.assertEqual(re.findall(r"### LOOP: (\d+)/3", log),
                                 [str(i) for i in range(2, failed + 1)])
                self.assertEqual(log.count("Time: 1 [s]"), failed - 1)
                for i, directory in enumerate(("result", "result2", "result3"), 1):
                    info = case / directory / "runInfo.txt"
                    if i < failed:
                        self.assertEqual(info.read_text().split(), ["10", "100"])
                    else:
                        self.assertFalse(info.exists())

    def test_end_time(self):
        for start, end, steps in ((0, 0, 0), (0, 1, 1), (0, 100, 1), (0, 101, 2),
                                  (100, 99, 1), (100, 100, 1), (100, 101, 2)):
            with self.subTest(start=start, end=end), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                (case / "init.txt").write_text("NUM_THREAD=1\nFLAG_INPUT_SIGNAL=false\n")
                result = subprocess.run(
                    [DRIVER if start else EXE, *setup(case), "-t", str(end)], cwd=case,
                    env=dict(os.environ, EMATES_TEST_INJECTION="advance_one_step"),
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=10)
                self.assertEqual(result.returncode, int(end <= start), result.stdout[-1500:])
                if end <= start:
                    self.assertIn(f"end time {end} ms must be later than current time {start} ms",
                                  result.stdout)
                info = case / "result" / "runInfo.txt"
                if steps:
                    self.assertEqual(info.read_text().split(), [str(steps), "100"])
                else:
                    self.assertFalse(info.exists())


class LaneInspection(unittest.TestCase):
    def test_redraw(self):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            (case / "init.txt").write_text(INVALID)
            result = subprocess.run([EXE, *setup(case)], cwd=case, timeout=10, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            self.assertEqual(result.returncode, 0, result.stdout[-1500:])
            self.assertIn("lane connectivity error occurred", result.stdout)
            image = (case / "result.ppm").read_bytes()
            header = b"P6\n256 256\n255\n"
            self.assertTrue(image.startswith(header))
            pixels = image[len(header):]
            self.assertEqual(len(pixels), 256 * 256 * 3)
            # Require road geometry in the centre, away from the clock.
            centre = pixels[96 * 256 * 3:160 * 256 * 3]
            self.assertGreater(len({centre[i:i + 3] for i in range(0, len(centre), 3)}), 1)
            self.assertFalse((case / "result/runInfo.txt").exists())


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    if sys.argv[1] != "LaneInspection":
        DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
