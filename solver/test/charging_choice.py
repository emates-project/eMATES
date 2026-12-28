"""Compare admission shares, realized waits, queues and target changes on a corridor."""
import csv
from collections import Counter, defaultdict
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile


def run(exe, root, seed, extra=(), invalid=False, time_cost=False):
    def write(name, rows):
        (root / (name + ".txt")).write_text("\n".join(rows) + "\n")
    nodes = [0, 1, 2, 19, 21, 20, 10]
    positions = [0, 1950, 2050, 2150, 2250, 4450, 4550]
    write("network", ["0,11,1",
                      *(f"{b},1111,{a},{c}" for a, b, c in zip(nodes, nodes[1:], nodes[2:])),
                      "10,11,20"])
    write("mapPosition", [f"{n},{x},0,0" for n, x in zip(nodes, positions)])
    write("unsignalizedIntersection", map(str, nodes[1:-1]))
    write("vehicleFamily", ["8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,0.45,2.2,0.3,0.01,0.9,8"])
    write("fixedGenerateTable", [f"{1000+6000*i},0,10,8-1,0" for i in range(12)])
    write("vehicleRoutingParam", ["0,1,0,0,0,1,0,1" if time_cost else "1,0,0,0,0,0,0,0"])
    write("csList", ["19,1,45,ALLOW,0,0", "21,1,45,ALLOW,0,0"])
    strategy = "WAITING_SUM_COST" if time_cost else "COST"
    write("init", ["NUM_THREAD=1", "RECEIVE_WAITING_INFO_RATE=1",
                   f"CS_SEARCH_STRATEGY_RECV_INFO={strategy}", f"CS_SEARCH_STRATEGY_ORDINAL={strategy}",
                   "FLAG_OUTPUT_EV_VISITS=true", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
                   f"RESULT_RUN_INFO_FILE={os.devnull}", *extra])
    result = subprocess.run(
        [exe, "-d", str(root) + "/", "-r", str(seed), "-t", "800000", "-s", "-m", "-L",
         "--gen-ev", "--no-generate-random-vehicle", "--no-cache-routing-read",
         "--no-cache-routing-write"], cwd=root, env=dict(os.environ, OMP_NUM_THREADS="1"),
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=90)
    if invalid:
        assert result.returncode and extra[-1].split("=")[0] in result.stdout, extra
        return
    assert result.returncode == 0, result.stdout[-1200:]
    choices = defaultdict(list)
    for vehicle, target in re.findall(r"selected CS Veh: (\d+) CS: (\d+)", result.stdout):
        choices[vehicle].append(target)
    folder = root / "result"
    with (folder / "evVisits.csv").open() as f:
        visits = [r for r in csv.DictReader(f) if r["state"] == "restarted"]
    counts = Counter(r["cs_id"] for r in visits)
    waits = sorted(int(r["wait_ms"]) for r in visits)
    changes = [sum(x != y for x, y in zip(seq, seq[1:])) for seq in choices.values()]
    queues = [[sum(r["cs_id"] == station and int(r["entry_ms"]) <= t < int(r["charge_start_ms"])
                   for r in visits) for t in range(0, 800000, 1000)]
              for station in ("000019", "000021")]
    assert waits and choices, result.stdout[-1200:]
    print(seed, extra[:1], counts, "P95 ms", waits[math.ceil(.95*len(waits))-1],
          "queue SD", [round(statistics.pstdev(q), 3) for q in queues],
          "changes", changes, flush=True)
    return counts, changes, dict(choices), [p.read_bytes() for p in
        (folder / "evVisits.csv", folder / "vehicleTrip.txt", folder / "routeObservations.csv")]


def simulate(seed, *extra, invalid=False):
    with tempfile.TemporaryDirectory() as temporary:
        return run(Path(sys.argv[1]).resolve(), Path(temporary), seed, extra, invalid)


if __name__ == "__main__":
    manual = Path(__file__).resolve().parents[2] / "doc/manual/charging-routing.md"
    block, = re.findall(r"^```text\n(CS_SELECTION_RULE=TOP_K_LOGIT\n.*?)^```$",
                        manual.read_text(encoding="utf-8"), re.M | re.S)
    settings = block.strip().splitlines()
    config = dict(row.split("=") for row in settings)
    assert config["CS_LOGIT_K"] == "2"
    t = float(config["CS_LOGIT_TEMPERATURE"])
    assert math.isclose(1 / (1 + math.exp(-60 / t)), 0.8, abs_tol=1e-8)
    with tempfile.TemporaryDirectory() as temporary:
        run(Path(sys.argv[1]).resolve(), Path(temporary), 131, settings, time_cost=True)

    logit = ("CS_SELECTION_RULE=TOP_K_LOGIT", "CS_LOGIT_K=2", "CS_LOGIT_TEMPERATURE=200")
    for bad in ("CS_LOGIT_K=0", "CS_LOGIT_K=1.1", "CS_LOGIT_TEMPERATURE=0",
                "CS_LOGIT_TEMPERATURE=inf", "CS_SELECTION_RULE=unknown"):
        simulate(1, bad, invalid=True)
    total = Counter()
    inflows = []
    for seed in (1, 131, 132):
        baseline = simulate(seed)
        switched = simulate(seed, *logit)
        kept = simulate(seed, *logit, "FLAG_KEEP_CHARGING_TARGET=true")
        limited = simulate(seed, *logit, "CS_SWITCH_MIN_GAIN=1000",
                           "CS_SWITCH_MIN_INTERVAL_MS=60000")
        assert not any(limited[1]), limited[1]
        assert sum(limited[0].values()) == sum(switched[0].values())
        inflows.append(limited[0])
        print("Switch limits", seed, "per EV", limited[1], "admissions", limited[0])
        assert baseline[0]["000021"] == 0, baseline[0]
        assert sum(switched[0].values()) == sum(kept[0].values()) == sum(baseline[0].values())
        assert not any(kept[1]), kept[1]
        assert any(switched[1]), switched[1]
        total.update(kept[0])
        if seed == 1:
            assert baseline == simulate(seed, "CS_SELECTION_RULE=ARGMIN")
            assert switched == simulate(seed, *logit)
            assert switched == simulate(seed, *logit, "CS_SWITCH_MIN_GAIN=0",
                                        "CS_SWITCH_MIN_INTERVAL_MS=0")
            assert kept == simulate(seed, *logit, "FLAG_KEEP_CHARGING_TARGET=true",
                                    "CS_SWITCH_MIN_GAIN=2", "CS_SWITCH_MIN_INTERVAL_MS=1")
    assert total["000019"] and total["000021"], total
    for station in ("000019", "000021"):
        counts = [row[station] for row in inflows]
        print("Admissions", station, counts, "between-seed SD", statistics.pstdev(counts))
