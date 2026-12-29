"""Measure merge throughput, diverge discharge and alternative-route use."""

import argparse
from collections import Counter
import csv
from pathlib import Path
import tempfile

import benchmark_support as benchmark
from routing_fixture import rows


def simulate(exe, files, demand, counters, stop_ms):
    """Check requested OD against actual exits and read detector crossings."""
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        files["init.txt"] = [
            "NUM_THREAD=1", "RUN_INFO_INTERVAL_MS=1000000",
            "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
            "SPEED_LIMIT_SECTION=60", "SPEED_LIMIT_INTERSECTION=60",
        ]
        files["fixedGenerateTable.txt"] = [
            f"{t},{a},{b},2-1,0" for t, a, b in sorted(demand)]
        files["trafficCounter.txt"] = [
            f"{i},{a},{b},10,60000" for i, (a, b) in enumerate(counters, 1)]
        for name, lines in files.items():
            path = root / name
            path.parent.mkdir(exist_ok=True)
            path.write_text("\n".join(lines) + "\n")
        benchmark.simulate(exe, root, stop_ms, counters=True,
                           extra=("--cache-routing-probability", "0"))
        trips = {}
        with (root / "result/routeObservations.csv").open(newline="") as stream:
            for r in csv.DictReader(stream):
                vid = r["vehicle_id"]
                if (vid in trips or r["status"] != "exited"
                        or r["actual_exit"] != r["requested_goal"]
                        or int(r["prohibited_entries"]) or int(r["goal_changes"])):
                    raise AssertionError(r)
                trips[vid] = int(r["requested_origin"]), int(r["actual_exit"])
        if Counter(trips.values()) != Counter((a, b) for _, a, b in demand):
            raise AssertionError("scheduled OD and actual exits disagree")
        detectors = []
        for i in range(1, len(counters) + 1):
            hits = rows(root / f"result/inst/trcd{i:06d}.txt")
            detectors.append([(int(r[0]), r[2]) for r in hits])
        return trips, detectors


def check_crossings(trips, hits):
    if Counter(vid for _, vid in hits) != Counter(trips.keys()):
        raise AssertionError("expected exactly one crossing per vehicle")


def corridor(exe, main_ms, turn_every):
    # 無信号の合流点から1 km先の分岐に車列を作り、青で放流する。
    # Hold a queue at a diverge 1 km beyond a priority merge, then release it.
    files = {
        "network.txt": ["1,11,10", "3,11,10", "10,111111,1,3,11",
                        "11,111111,10,2,4", "2,11,11", "4,11,11"],
        "mapPosition.txt": ["1,-350,0,0", "3,0,-350,0", "10,0,0,0",
                            "11,1000,0,0", "2,1350,0,0", "4,1000,350,0"],
        "unsignalizedIntersection.txt": ["10"],
        "signals/000011.msf": ["0 86400000 900000 180000 720000"],
        "signals/000011.msa": ["2", "2 0 2 2 0 2 2 0 2", "1 0 2 2 0 2 2 0 2"],
    }
    demand = [(t, origin, 4 if i % turn_every == 0 else 2)
              for origin, start, gap in ((1, 1000, main_ms), (3, 2200, 2500))
              for i, t in enumerate(range(start, 180000, gap), 1)]
    trips, (merge, through, turn) = simulate(
        exe, files, demand, [(10, 11), (11, 2), (11, 4)], 600000)
    check_crossings(trips, merge)
    check_crossings(trips, through + turn)
    entered = {vid: ms for ms, vid in merge}
    for target, events in ((2, through), (4, turn)):
        for ms, vid in events:
            if ms < 180000 or ms <= entered[vid] or trips[vid][1] != target:
                raise AssertionError((vid, ms, target))
    # 観測区間の実流率を記録する。目標容量は設定しない。
    # Report finite-window rates without assuming a target capacity.
    arrivals = Counter(trips[vid][0] for t, vid in merge if 60000 <= t < 180000)
    departures = Counter(trips[vid][1] for t, vid in through + turn if 190000 <= t < 250000)
    m, d = sum(arrivals.values()), sum(departures.values())
    if not m or not d:
        raise AssertionError("empty flow measurement window")
    return {
        "exited_vehicles": len(trips),
        "main_requests_per_h": 3600000 / main_ms, "side_requests_per_h": 1440,
        "requested_turn_share": 1 / turn_every,
        "merge_window_s": [60, 180], "main_vehicles": arrivals[1],
        "side_vehicles": arrivals[3], "side_share": arrivals[3] / m,
        "merge_vehicles_per_h": m * 30,
        "first_side_merge_s": min(t for t, vid in merge if trips[vid][0] == 3) / 1000,
        "diverge_window_s": [190, 250], "through_vehicles": departures[2],
        "turn_vehicles": departures[4], "turn_share": departures[4] / d,
        "diverge_vehicles_per_h": d * 60,
    }


def route_choice(exe, probability):
    # 10→13の候補採択確率。実際の経路分担率は検知器で別に測る。
    # Weight by distance. Eligibility of the shorter branch is an input,
    # distinct from the observed fraction choosing it.
    files = {
        "network.txt": ["1,11,10", "10,111111,1,13,21", "21,1111,10,22",
                        "22,1111,21,13", "13,111111,10,2,22", "2,11,13"],
        "mapPosition.txt": ["1,-180,0,0", "10,0,0,0", "21,100,120,0",
                            "22,300,120,0", "13,400,0,0", "2,580,0,0"],
        "unsignalizedIntersection.txt": ["10", "13", "21", "22"],
        "vehicleRoutingProbability.txt": [f"10,13,{probability},2-1"],
        "vehicleRoutingParam.txt": ["1,0,0,0,0,0,0"],
    }
    demand = [(1000 + i * 3000, 1, 2) for i in range(40)]
    trips, (short, long) = simulate(exe, files, demand, [(10, 13), (10, 21)], 260000)
    check_crossings(trips, short + long)
    if (probability == 0 and short) or (probability == 1 and long):
        raise AssertionError("wrong branch under deterministic eligibility")
    return {
        "short_eligibility": probability, "short_vehicles": len(short),
        "long_vehicles": len(long), "short_share": len(short) / len(trips),
        "exited_vehicles": len(trips),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    exe = args.exe.resolve()
    report = {
        "seed": 1, "threads": 1, "speed_limit_kmh": 60,
        "corridor": [corridor(exe, gap, turn_every)
                     for gap, turn_every in ((2500, 2), (7500, 2), (2500, 4))],
        "route_choice": [route_choice(exe, p) for p in (0, 0.5, 1)],
    }
    benchmark.report(report, args.output)


if __name__ == "__main__":
    main()
