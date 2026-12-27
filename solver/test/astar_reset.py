"""Check repeated A* queries. Add --benchmark and --reference <older driver> for timings."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from manual_samples import EXAMPLES


def measure(exe, name, benchmark):
    env = dict(os.environ, OMP_NUM_THREADS="1")
    if benchmark:
        env["EMATES_RESET_BENCHMARK"] = "1"
    if name == "Data3":
        env["EMATES_RESET_DATA3"] = "1"
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        if name == "states":
            args = [exe, "--states"]
        else:
            sample = EXAMPLES / name
            shutil.copytree(sample / "signals", case / "signals")
            for file in ("network.txt", "mapPosition.txt", "unsignalizedIntersection.txt"):
                if (sample / file).is_file():
                    shutil.copyfile(sample / file, case / file)
            (case / "init.txt").write_text("NUM_THREAD=1\n")
            args = [exe, "-d", tmp + "/", "-r", "823", "-t", "1000", "-c", "1",
                    "-s", "-m", "-L", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
        proc = subprocess.run(args, cwd=tmp, env=env, timeout=120, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if proc.returncode:
            raise RuntimeError(proc.stdout[-1800:])
        paths = {}
        for line in proc.stdout.splitlines():
            if line.startswith("ASTAR "):
                print(name, exe.name, line[6:])
            elif line.startswith("PATH "):
                _, key, route = line.split(" ", 2)
                paths[key] = route
        if name != "states":
            for router in ("base", "hierarchy"):
                if paths[router + "-trip"] != paths[router + "-again"]:
                    raise AssertionError("failure altered the next trip")
        return paths


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument("--reference", type=Path)
    args = parser.parse_args()
    print("network binary query states reached scanned reset_us total_us peak_KiB")
    for sample in ("Data1", "Data3", "states"):
        result = measure(args.driver.resolve(), sample, args.benchmark)
        if args.reference and result != measure(args.reference.resolve(), sample, args.benchmark):
            raise AssertionError(f"route or cost differs for {sample}")
