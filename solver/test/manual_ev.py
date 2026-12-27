"""Run the documented examples in a disposable copy without invoking a shell."""
import csv
import json
import math
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MANUAL = ROOT / "doc" / "manual"
SCENARIO = "examples/EV01-SingleVehicle"


def run_examples(calc, root):
    text = (MANUAL / "quickstart.md").read_text(encoding="utf-8")
    blocks = re.findall(r"^```bash\n(.*?)^```$", text, re.M | re.S)
    assert len(blocks) == 2
    for block, case, end in zip(blocks, ["full", "short"], ["250000", "30000"]):
        # Accept only the three documented operations. Keep paths inside root.
        mkdir, copy, run = map(shlex.split, block.strip().splitlines())
        relative = f"build/ev-demo/{case}"
        assert mkdir == ["mkdir", "-p", relative]
        assert copy == ["cp", SCENARIO + "/*.txt", relative + "/"]
        path = root / relative
        path.mkdir(parents=True)
        for source in (ROOT / SCENARIO).glob("*.txt"):
            shutil.copyfile(source, path / source.name)
        assert run[:7] == ["./build/solver/advmates-calc", "-d", relative + "/",
                           "-r", "16", "-t", end]
        assert run[7:] == ["-s", "-m", "-L", "--gen-ev", "--no-generate-random-vehicle",
                            "--no-cache-routing-read", "--no-cache-routing-write"]
        log = subprocess.run([calc] + run[1:], cwd=root,
                             env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"),
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             encoding="utf-8", errors="replace")
        assert log.returncode == 0, log.stdout[-2000:]
        result = path / "result"
        with (result / "vehicleTrip.txt").open() as f:
            trip, = csv.reader(f)
        with (result / "routeObservations.csv").open() as f:
            obs, = csv.DictReader(f)
        with (result / "evVisits.csv").open() as f:
            visit, = csv.DictReader(f)
        assert (visit["vehicle_id"], visit["trip_start_ms"]) == (trip[0], trip[2]), visit
        assert 0 <= float(visit["recorded_soc"]) <= 1, visit
        assert trip[0] == obs["vehicle_id"] and trip[1:3] == ["8-1", "1000"], trip
        assert obs["requested_origin"] == "000000" and obs["requested_goal"] == "000010", obs
        assert obs["goal_changes"] == obs["search_failures"] == "0", obs
        if case == "full":
            assert obs["status"] == "exited" and obs["actual_exit"] == "000010", obs
            assert len(trip) == 19 and trip[16] == "000019", trip
            assert 195000 <= int(trip[3]) <= 211000 and int(trip[11]) > 0, trip
            assert 2750 < float(trip[15]) < 2820 and 0.50 <= float(trip[17]) <= 0.58, trip
            assert visit["cs_id"] == trip[16] and visit["state"] == "restarted", visit
            assert float(visit["entry_soc"]) < float(visit["charge_end_soc"]) == 0.8, visit
            assert math.isclose(float(visit["recorded_soc"]), float(trip[17]), abs_tol=1e-6), visit
            with (result / "evAuxiliary.csv").open() as f:
                aux, = csv.DictReader(f)
            assert aux["vehicle_id"] == trip[0] and aux["mode"] == "split", aux
            base, hvac = float(aux["base_J"]), float(aux["hvac_J"])
            assert base > 0 and math.isclose(hvac, 9 * base, rel_tol=1e-4), aux
            assert math.isclose(base + hvac, float(aux["total_J"]), rel_tol=1e-4), aux
        else:
            assert obs["status"] == "unfinished" and not obs["actual_exit"], obs
            assert len(trip) == 8 and trip[3:5] == ["******", "29000"], trip
            assert visit["state"] == "unvisited" and visit["visit_index"] == "0", visit
            assert not visit["entry_soc"] and not visit["charge_end_soc"], visit
        print(case, obs["status"], ",".join(trip))


def analyze_examples(root):
    text = (MANUAL / "outputs.md").read_text(encoding="utf-8")
    block, = re.findall(r"^```bash\n(.*?)^```$", text, re.M | re.S)
    commands = block.strip().splitlines()
    assert len(commands) == 2
    for case, line in zip(("full", "short"), commands):
        cmd = shlex.split(line)
        assert cmd == ["python3", "-B", "doc/manual/analyze_trips.py",
                       f"build/ev-demo/{case}/result"]
        raw = subprocess.check_output([sys.executable, "-B", str(ROOT / cmd[2]), cmd[3]],
                                      cwd=root, encoding="utf-8")
        counts = json.loads(raw)
        expected = {"trips": 1, "completed": 1, "reached_goal": 1, "ev_completed": 1,
                    "charged": 1, "wait_ms": 0, "service_ms": 20500}
        if case == "short":
            expected = {"trips": 1, "unfinished": 1, "completed": 0, "charged": 0}
        table_row, = (row for row in text.splitlines() if row.startswith(f"| `{case}` |"))
        for key, value in expected.items():
            assert counts[key] == value and f"`{key}={value}`" in table_row, counts
        assert all(v == 0 for k, v in counts.items() if k not in expected), counts
        print(case, raw.strip())


def check_depletion(calc, root):
    # A depleted EV can remain on the road at shutdown with an eight-field trip.
    case = root / "depleted"
    case.mkdir()
    for source in (ROOT / SCENARIO).glob("*.txt"):
        shutil.copyfile(source, case / source.name)
    (case / "evBattery.txt").write_text("8-1,0.0001\n", encoding="ascii")
    run = [calc, "-d", "depleted/", "-r", "16", "-t", "10000", "-s", "-m", "-L",
           "--gen-ev", "--no-generate-random-vehicle", "--no-cache-routing-read",
           "--no-cache-routing-write"]
    proc = subprocess.run(run, cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert proc.returncode == 0, proc.stdout[-2000:]
    raw = subprocess.check_output([sys.executable, "-B", str(MANUAL / "analyze_trips.py"),
                                   str(case / "result")], encoding="utf-8")
    counts = json.loads(raw)
    assert counts["trips"] == counts["stranded"] == 1, counts
    assert counts["completed"] == counts["unfinished"] == counts["reached_goal"] == 0, counts
    print("depleted", raw.strip())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        run_examples(sys.argv[1], Path(temp))
        analyze_examples(Path(temp))
        check_depletion(sys.argv[1], Path(temp))
