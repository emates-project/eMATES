"""Compare OpenMP settings with independent output directories on POSIX hosts.

Usage: python3 -B solver/test/benchmark_threads.py build/solver/advmates-calc
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import platform
import resource
import subprocess
import tempfile
import time

from thread_settings import DATA, environment, prepare, run_solver


def prepare_large(case, copies):
    # Independent copies keep the topology and demand of each junction fixed
    # while increasing the number of concurrently active vehicles and lanes.
    network, positions, trips = [], [], []
    nodes = (DATA / "network.txt").read_text().splitlines()
    points = (DATA / "mapPosition.txt").read_text().splitlines()
    for n in range(copies):
        index = n * 5
        for line in nodes:
            if line.strip():
                node, kind, *neighbors = line.split(",")
                network.append(",".join([str(index + int(node)), kind,
                                         *(str(index + int(i)) for i in neighbors)]))
        for line in points:
            if line.strip():
                node, x, y, z = map(int, line.split(","))
                positions.append(f"{index + node},{x + 500 * (n % 10)},{y + 500 * (n // 10)},{z}")
        for start, end in ((1, 3), (2, 4), (3, 1), (4, 2)):
            for ms in range(1000, 30000, 4000):
                trips.append(f"{ms},{index + start},{index + end},2-1,0")
    for name, rows in (("network", network), ("mapPosition", positions),
                       ("fixedGenerateTable", trips)):
        (case / (name + ".txt")).write_text("\n".join(rows) + "\n")


def results(case):
    rows = sorted((case / "result" / "vehicleTrip.txt").read_bytes().splitlines())
    if not rows:
        raise AssertionError("No vehicle trips")
    return dict(trips=len(rows), completed=sum(b"******" not in row for row in rows),
                trip_sha256=hashlib.sha256(b"\n".join(rows)).hexdigest())


def child_cpu():
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return usage.ru_utime + usage.ru_stime


def batch(exe, jobs, threads, wait, large, copies):
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(max_workers=jobs) as pool:
        cases = [Path(tmp) / str(i) for i in range(jobs)]
        for case in cases:
            case.mkdir()
            prepare(case, "" if large else "RANDOM_OD_FACTOR=5")
            if large:
                prepare_large(case, copies)
        settings = environment(threads, wait)
        options = ["--no-generate-random-vehicle"] if large else []
        duration = 40000 if large else 20000
        before, start = child_cpu(), time.perf_counter()
        runs = [pool.submit(run_solver, exe, case, settings, duration, *options) for case in cases]
        teams = [run.result() for run in runs]
        wall, cpu = time.perf_counter() - start, child_cpu() - before
        return dict(duration_ms=duration, jobs=jobs, omp_num_threads=threads,
                    wait_policy=wait or "default", wall_s=round(wall, 6), cpu_s=round(cpu, 6),
                    runs=[dict(source=s, configured=m, first_team=t, **results(case))
                          for case, (s, m, t) in zip(cases, teams)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("solver", type=Path)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--copies", type=int, default=64)
    parser.add_argument("--repeat", type=int, default=3)
    args = parser.parse_args()
    if min(args.threads, args.jobs, args.copies, args.repeat) < 1:
        parser.error("Counts must be positive")
    exe = args.solver.resolve()
    try:
        revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=DATA,
                                           text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        revision = None
    print(json.dumps(dict(host=platform.platform(), cpus=os.cpu_count(), seed=1, step_ms=100,
                          revision=revision, copies=args.copies, cache=False, omp_dynamic=False,
                          solver_sha256=hashlib.sha256(exe.read_bytes()).hexdigest())), flush=True)
    serial = False
    for large in (False, True):
        reference = None
        for repeat in range(args.repeat):
            for jobs in (1, args.jobs):
                for threads, policy in ((1, None), (args.threads, None), (args.threads, "PASSIVE")):
                    if serial and (threads != 1 or policy):
                        continue
                    row = batch(exe, jobs, threads, policy, large, args.copies)
                    serial = row["runs"][0]["source"] == "OpenMP disabled"
                    if reference is None:
                        reference = row["runs"][0]["trip_sha256"]
                    row.update(size="large" if large else "small", repeat=repeat + 1,
                               same_trips=all(r["trip_sha256"] == reference for r in row["runs"]))
                    print(json.dumps(row), flush=True)


if __name__ == "__main__":
    main()
