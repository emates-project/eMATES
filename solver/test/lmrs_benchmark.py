"""Reproducible LMRS sensitivity test. No fitted site parameters."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
import os
import statistics
import subprocess
import tempfile

from benchmark_support import report
from lane_horizon import events
from lane_preparation import prepare


def rows(path):
    with path.open() as stream:
        return list(csv.reader(line for line in stream if line.strip() and not line.startswith("#")))


def run(exe, seed, settings):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        prepare(root, "right", 400, "2-1", 50, 4, True)
        with (root / "init.txt").open("a") as f:
            f.write("FLAG_TRACE_LANE_LOOKAHEAD=true\nSPEED_LIMIT_SECTION=50\n")
            for key, value in settings.items():
                f.write(f"{key}={value}\n")
        requests = [1000, 3000, 5000, 7000, 9000, 11000]
        (root / "fixedGenerateTable.txt").write_text("".join(
            f"{time},0,4,2-1,0\n" for time in requests))
        (root / "trafficCounter.txt").write_text("1,1,2,-5,10000\n")
        (root / "inflowMonitor.txt").write_text("1,0\n")
        duration = 175000
        proc = subprocess.run([str(exe.resolve()), "-d", tmp + "/", "-r", str(seed),
                               "-t", str(duration), "-s", "-L", "--output-monitor-d",
                               "--no-output-monitor-s", "--no-generate-random-vehicle",
                               "--no-cache-routing-read", "--no-cache-routing-write"],
                              cwd=root, timeout=60, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, errors="replace",
                              env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
        if proc.returncode:
            raise RuntimeError(proc.stdout[-1500:])
        shifts = events(proc.stdout, "lane_shift")
        result = root / "result"
        with (result / "routeObservations.csv").open() as f:
            trips = sorted((r["vehicle_id"], r["status"], r["actual_exit"], r["recorded_ms"])
                           for r in csv.DictReader(f))
        inlet = rows(result / "inst/iflw000001.txt")
        if sorted(int(r[2]) for r in inlet) != requests or len(trips) != len(requests):
            raise AssertionError(("demand mismatch", inlet, trips))
        waits = [int(r[0]) - int(r[2]) for r in inlet]
        speeds = defaultdict(list)
        for r in rows(result / "inst/trcd000001.txt"):
            speeds[r[1]].append(float(r[6]) * 1000)  # detector records m/ms
        starts = [float(s["distance_m"]) for s in shifts if s["event"] == "start"]
        finished = sum(s["event"] == "finish" for s in shifts)
        if not starts or not speeds or finished > len(starts):
            raise AssertionError(("no usable lane changes", starts, finished, speeds))
        summary = dict(seed=seed, settings=settings, starts_m=starts, finished=finished,
                       completion_rate=finished / len(starts),
                       wrong_exits=sum(t[1] == "exited" and t[2] != "000004" for t in trips),
                       unfinished=sum(t[1] != "exited" for t in trips),
                       mean_wait_s=statistics.mean(waits) / 1000.,
                       lanes={key: dict(count=len(v), flow_veh_h=len(v) * 3600000 / duration,
                                        mean_mps=statistics.mean(v)) for key, v in speeds.items()})
        return summary, shifts, trips


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    manual = Path(__file__).resolve().parents[2] / "doc/manual/inputs.md"
    example = manual.read_text(encoding="utf-8").split("<!-- lmrs-example -->")[1].split("~~~")[1]
    defaults = dict(line.split("=", 1) for line in example.splitlines() if "=" in line)
    if len(defaults) != 7:
        raise AssertionError("expected seven documented LMRS inputs")
    output = []
    for seed in (1, 2):
        baseline, shifts, trips = run(args.exe, seed, {})
        explicit, switches, exits = run(args.exe, seed, defaults)
        if shifts != switches or trips != exits or dict(baseline, settings=defaults) != explicit:
            raise AssertionError("omission and explicit defaults must agree")
        if baseline["wrong_exits"] or baseline["unfinished"] or baseline["completion_rate"] != 1:
            raise AssertionError(baseline)
        output.append(explicit)
        positions = {}
        for time_s, distance_m in ((15, 300), (67, 150), (15, 150)):
            trial = dict(defaults, LMRS_TIME_S=time_s, LMRS_DISTANCE_M=distance_m)
            result = run(args.exe, seed, trial)[0]
            if (result["wrong_exits"] or result["unfinished"]
                    or result["completion_rate"] != 1
                    or len(result["starts_m"]) != len(baseline["starts_m"])):
                raise AssertionError(result)
            positions[time_s, distance_m] = statistics.median(result["starts_m"])
            output.append(result)
        # The longer horizon dominates. Test distance with short lookahead,
        # since the 67 s default alone can trigger an immediate lane change.
        if not (statistics.median(baseline["starts_m"]) < positions[15, 300]
                < positions[15, 150]):
            raise AssertionError(("preparation did not move downstream", seed, positions))
    report(output, args.output)


if __name__ == "__main__":
    main()
