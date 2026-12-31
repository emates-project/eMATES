"""Shared launcher and JSON output for traffic measurements."""
from collections import Counter
import csv
import json
import os
import subprocess


def simulate(exe, directory, until_ms, seed=1, *, trace=False, counters=False, extra=(), approach=False):
    """Run a single-threaded, fixed-demand case in its own input/output directory."""
    args = [str(exe.resolve()), "-d", directory.resolve().as_posix() + "/",
            "-r", str(seed), "-c", "1", "-t", str(until_ms), "-s", "-L",
            "--no-generate-random-vehicle", "--no-cache-routing-read",
            "--no-cache-routing-write", *extra]
    if counters:
        args.append("--output-monitor-d")
    env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE")
    for key in ("BRAKE", "MERGE", "HOLD", "OBSERVE", "APPROACH", "YELLOW_PAIR", "CONFLICT_SLEEP"):
        env.pop("EMATES_TEST_" + key, None)
    if approach:
        env["EMATES_TEST_APPROACH"] = "1"
    if trace:
        env["EMATES_TEST_OBSERVE"] = "1"
    result = subprocess.run(args, cwd=directory, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=150)
    if result.returncode:
        raise RuntimeError(result.stdout.decode(errors="replace")[-2000:])
    return result.stdout.decode(errors="replace")


def outcomes(directory, end_ms):
    # 正常退出に絞る前に全終了状態を数え、未記録の実退出と区別する。
    # Count all recorded outcomes before filtering for successful exits.
    records = {}
    with (directory / "result/routeObservations.csv").open() as stream:
        for row in csv.DictReader(stream):
            if int(row["recorded_ms"]) > end_ms:
                continue
            key = row["vehicle_id"]
            if key in records or not row["status"]:
                raise AssertionError(f"invalid route record {row}")
            records[key] = row
    if not records:
        raise AssertionError("missing route observations")
    return records, Counter(r["status"] for r in records.values())


def failure_reasons(directory, end_ms):
    path = directory / "result/routeEvents.csv"
    if not path.exists():
        return Counter()
    with path.open() as stream:
        return Counter(row["reason"] for row in csv.DictReader(stream)
                       if row["event"] == "routing_stopped" and int(row["time_ms"]) <= end_ms)


def report(data, path):
    text = json.dumps(data, indent=2, allow_nan=False)
    if path:
        path.write_text(text + "\n", encoding="utf-8")
    print(text)
