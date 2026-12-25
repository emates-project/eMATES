"""Run shipped sample data on fresh copies, including optional tram support."""
import csv
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

EXAMPLES = Path(__file__).resolve().parents[2] / "examples"


def run(calc, name, directory, end=120000, fixed_only=False):
    ignore = ["result*", "cache", "*.log"]
    if fixed_only:
        ignore += ["generateTable.txt", "defaultGenerateTable.txt",
                   "groupedGenerateTable.txt"]
    shutil.copytree(EXAMPLES / name, directory, ignore=shutil.ignore_patterns(*ignore))
    with (directory / "init.txt").open("a", encoding="utf-8") as init:
        init.write("\nNUM_THREAD=1\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
        if name in ("Data3", "Data4"):
            init.write("FLAG_STRICT_ROUTING=true\n")
    args = [calc, "-d", str(directory) + "/", "-r", "1", "-t", str(end),
            "-s", "-L", "--no-cache-routing-read", "--no-cache-routing-write"]
    if fixed_only:
        args.append("--no-generate-random-vehicle")
    proc = subprocess.run(args, cwd=directory, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
                          env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
    log = re.sub(r"\x1b\[[\d;]*m", "", proc.stdout)
    issues = [line for line in log.splitlines()
              if re.search(r"\[(error|warning)\]|failed|invalid", line, re.I)
              and not re.fullmatch(r"\[warning\]\s+VehicleTypeProperty\[(2|5)-1\] has been overwritten", line)]
    if proc.returncode or issues:
        raise AssertionError((name, proc.returncode, issues[:8], log[-700:]))
    result = directory / "result"
    with (result / "vehicleTrip.txt").open() as f:
        trips = list(csv.reader(f))
    assert trips and all(len(row) == 8 for row in trips), name
    if name in ("Data3", "Data4"):
        with (result / "routeObservations.csv").open() as f:
            obs = list(csv.DictReader(f))
        fixed = [row for row in obs if row["vehicle_type"] == "2-3"]
        assert fixed, name
        for row in fixed:
            assert row["requested_goal"] == row["final_goal"] == "000008", row
            assert row["search_failures"] == row["goal_changes"] == "0", row
            assert row["status"] in ("exited", "unfinished"), row
            if fixed_only or row["status"] == "exited":
                assert row["actual_exit"] == "000008", row
    if name == "DataPT1":
        assert {"999-0", "999-1"}.issubset({t[1] for t in trips if t[3] != "******"}), trips
    print(name, len(trips), "trips", end, "ms", flush=True)
    return result


def monitors(result, prefixes):
    for prefix in prefixes:
        for number in range(1, 5):
            path = result / "inst" / f"{prefix}{number:06d}.txt"
            assert path.is_file(), path


def main(calc, trams, pedestrians):
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for number in range(1, 9):
            name = f"Data{number}"
            result = run(calc, name, root / name)
            if number in (4, 5):
                monitors(result, ["trcd", "trcs", "iflw", "cnvy", "lnfd", "lnfs"])
            if number == 6:
                monitors(result, ["lnfd", "lnfs"])
        for name in ("Data3", "Data4"):
            run(calc, name, root / (name + "-fixed"), 720000, fixed_only=True)
        if trams.upper() in ("ON", "TRUE", "1", "YES"):
            result = run(calc, "DataPT1", root / "DataPT1", 90000)
            if pedestrians.upper() in ("ON", "TRUE", "1", "YES"):
                monitors(result, ["piflw"])


if __name__ == "__main__":
    main(*sys.argv[1:])
