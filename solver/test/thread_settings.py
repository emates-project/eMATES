"""Check the configured OpenMP count separately from the first actual team."""

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
RUNTIME = "OpenMP runtime (OMP_NUM_THREADS set)"


def environment(threads=None, wait="PASSIVE"):
    env = dict(os.environ)
    for key in ("OMP_NUM_THREADS", "OMP_THREAD_LIMIT", "OMP_WAIT_POLICY"):
        env.pop(key, None)
    env["OMP_DYNAMIC"] = "FALSE"
    if threads:
        env["OMP_NUM_THREADS"] = str(threads)
    if wait:
        env["OMP_WAIT_POLICY"] = wait
    return env


def prepare(case, settings):
    for name in ("network.txt", "mapPosition.txt"):
        shutil.copyfile(DATA / name, case / name)
    shutil.copytree(DATA / "signals", case / "signals")
    (case / "init.txt").write_text(f"RESULT_RUN_INFO_FILE={os.devnull}\n{settings}\n")


def run_solver(exe, case, env, duration_ms, *options):
    proc = subprocess.run(
        [exe, "-d", str(case) + "/", "-r", "1", "-t", str(duration_ms), "-s", "-m", "-L",
         "--no-cache-routing-read", "--no-cache-routing-write", *options], env=env, cwd=case,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120, text=True, errors="replace")
    log = re.sub(r"\x1b\[[\d;]*m", "", proc.stdout)
    if proc.returncode:
        raise RuntimeError(f"Exit {proc.returncode}: {log[-1500:]}")

    def field(label):
        matches = re.findall(label + r": ([^\r\n]+)", log)
        if len(matches) != 1:
            raise AssertionError((label, matches, log[:1200]))
        return matches[0].strip()

    return (field("thread setting source"), int(field("number of threads")),
            int(field("first action team size")))


class ThreadSettingsTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "posix", "POSIX child CPU accounting")
    def test_manual_benchmark(self):
        root = DATA.parents[1]
        manual = (root / "doc/manual/cli.md").read_text(encoding="utf-8")
        example, = re.findall(r"```sh\n([^\n]+)\n```", manual)
        command = example.split()
        self.assertEqual(command[:4], ["python3", "-B", "solver/test/benchmark_threads.py",
                                      "build/solver/advmates-calc"])
        output = subprocess.check_output(
            [sys.executable, "-B", root / command[2], EXE, *command[4:]], text=True)
        metadata, *runs = map(json.loads, output.splitlines())
        self.assertEqual(metadata["copies"], 1)
        self.assertEqual(len(runs), 12 if OPENMP else 4)
        for row in runs:
            self.assertEqual(len(row["runs"]), row["jobs"])
            self.assertTrue(row["same_trips"], row)
            for run in row["runs"]:
                self.assertEqual(run["first_team"], row["omp_num_threads"] if OPENMP else 1)

    def test_precedence(self):
        # Default case uses a team limit so even many-core hosts start only one worker.
        cases = (
            (None, None, (), 1, "OpenMP runtime default", None, 1),
            (1, None, (), 3, RUNTIME, 1, 1),
            ("2,1", 0, (), 3, RUNTIME, 2, 2),
            (1, 2, (), 3, "NUM_THREAD", 2, 2),
            (1, 2, ("-c", "0"), 3, "NUM_THREAD", 2, 2),
            (2, 0, ("-C", "-1"), 3, RUNTIME, 2, 2),
            (3, 2, ("-c", "1"), 3, "-c", 1, 1),
            (3, 1, ("--num-cores", "1"), 3, "-c", 1, 1),
            (2, None, (), 1, RUNTIME, 2, 1),
        )
        reference = None
        for env_count, setting, cli, limit, source, maximum, team in cases:
            with self.subTest(env=env_count, setting=setting, cli=cli, limit=limit), \
                    tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                prepare(case, "" if setting is None else f"NUM_THREAD={setting}")
                (case / "fixedGenerateTable.txt").write_text("1000,1,3,2-1,0\n")
                env = environment(env_count)
                env["OMP_THREAD_LIMIT"] = str(limit)
                actual = run_solver(EXE, case, env, 30000, "--no-generate-random-vehicle", *cli)
                if OPENMP:
                    self.assertGreaterEqual(actual[1], 1)
                    self.assertEqual(actual, (source, maximum or actual[1], team))
                else:
                    self.assertEqual(actual, ("OpenMP disabled", 1, 1))
                trip = (case / "result" / "vehicleTrip.txt").read_bytes()
                self.assertEqual(len(trip.splitlines()), 1)
                self.assertNotIn(b"******", trip)
                if reference is None:
                    reference = trip
                self.assertEqual(trip, reference)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    OPENMP = bool(int(sys.argv.pop(1)))
    unittest.main()
