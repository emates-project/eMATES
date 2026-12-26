"""Run with python3 solver/test/traffic_counter.py build/solver/advmates-calc."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
NO_DETAIL = "--no-output-monitor-d"
NO_SUMMARY = "--no-output-monitor-s"


def run(vehicles, interval, *options, exe=None, invalid=False, duration=100000):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        for name in ("network.txt", "mapPosition.txt"):
            shutil.copy(DATA / name, case)
        shutil.copytree(DATA / "signals", case / "signals")
        (case / "init.txt").write_text("NUM_THREAD=1\n")
        (case / "fixedGenerateTable.txt").write_text(vehicles)
        (case / "trafficCounter.txt").write_text(f"# detector\n\n1,1,0,50,{interval}\n")
        process = subprocess.run(
            [exe or EXE, "-d", tmp + "/", "-r", "1", "-t", str(duration), "-s", "-L",
             "--no-generate-random-vehicle", *options],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60,
        )
        if invalid:
            return process
        process.check_returncode()
        result = case / "result"
        detail = result / "inst" / "trcd000001.txt"
        summary = result / "inst" / "trcs000001.txt"
        return (detail.read_text(), summary.read_text(),
                (result / "vehicleTrip.txt").read_bytes())


def rows(text):
    return [line.split(",") for line in text.splitlines() if not line.startswith("#")]


class TrafficCounterTest(unittest.TestCase):
    def test_invalid_interval(self):
        for value in ("0", "25050", "-100", "", "100.0", "100ms", "4294967300"):
            for flags in ((), (NO_DETAIL, NO_SUMMARY)):
                with self.subTest(value=value, flags=flags):
                    proc = run("", value, *flags, invalid=True, duration=1000)
                    self.assertEqual(proc.returncode, 1, proc.stdout[-1000:])
                    self.assertIn(f"trafficCounter.txt:3: traffic counter ID=000001 "
                                  f"interval_ms={value} ", proc.stdout)
                    self.assertIn("step_ms=100", proc.stdout)
                    self.assertNotRegex(proc.stdout, r"(?m)^Time:")

    def test_actual_step(self):
        for exe, interval in ((EXE, 30000), (HALF_STEP, 25050)):
            if exe is None:
                continue  # Direct invocation without the optional 50 ms driver.
            with self.subTest(interval=interval):
                detail, summary, _ = run("1000,1,3,20,0\n", interval, exe=exe, duration=60000)
                self.assertEqual(len(rows(detail)), 1)
                self.assertEqual([int(row[1]) for row in rows(summary)], [interval, 2 * interval])
                self.assertEqual([int(row[6]) for row in rows(summary)], [1, 0])

    def test_lanes_and_classes(self):
        vehicles = "".join(f"{ms},1,3,{kind},0\n"
                           for ms in (1000, 6000, 12000) for kind in (20, 50))
        detail, summary, trips = run(vehicles, 10000)
        lanes = re.findall(r"lane\[(\d+)\]", summary)
        passages = rows(detail)
        self.assertEqual(len(lanes), 2)
        self.assertEqual({p[1] for p in passages}, set(lanes))
        self.assertEqual(len({p[2] for p in passages}), 6)
        self.assertEqual(len(passages), 6)
        self.assertEqual(len(rows(summary)), 10)
        for row in rows(summary):
            begin, end = map(int, row[:2])
            window = [p for p in passages if begin < int(p[0]) <= end]
            expected = [sum(p[1] == lane and p[3] == kind for p in window)
                        for lane in lanes for kind in ("2-0", "5-0")]
            self.assertEqual(list(map(int, row[8:])), expected)
            self.assertEqual(list(map(int, row[6:8])),
                             [sum(expected[::2]), sum(expected[1::2])])
        self.assertEqual(list(map(int, rows(summary)[-1][3:6])), [6, 3, 3])

        for flags in [(NO_DETAIL,), (NO_SUMMARY,), (NO_DETAIL, NO_SUMMARY)]:
            with self.subTest(flags=flags):
                d, s, t = run(vehicles, 10000, *flags)
                self.assertEqual(t, trips)
                self.assertEqual(rows(d), [] if NO_DETAIL in flags else passages)
                self.assertEqual(rows(s), [] if NO_SUMMARY in flags else rows(summary))

    def test_interval_boundary(self):
        # The car passes at 7700 ms. The closing step belongs to the current bin.
        vehicle = "1000,1,3,20,0\n"
        for interval, first_bin in [(7600, 1), (7700, 0), (7800, 0)]:
            with self.subTest(interval=interval):
                detail, summary, trips = run(vehicle, interval)
                self.assertEqual([int(p[0]) for p in rows(detail)], [7700])
                counts = rows(summary)
                self.assertEqual(len(counts), 100000 // interval)
                for i, row in enumerate(counts):
                    self.assertEqual(int(row[3]), int(i >= first_bin))
                    self.assertEqual(int(row[6]), int(i == first_bin))
                _, summary_only, other_trips = run(vehicle, interval, NO_DETAIL)
                self.assertEqual(summary_only, summary)
                self.assertEqual(other_trips, trips)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    HALF_STEP = (Path(sys.argv.pop(1)).resolve()
                 if len(sys.argv) > 1 and Path(sys.argv[1]).is_file() else None)
    unittest.main()
