"""右折流率と対向交通 / Measure right-turn discharge under opposing demand."""
import argparse
import csv
import math
from pathlib import Path
import random
import tempfile

import benchmark_support as benchmark


START, END = 200_000, 1_000_000  # ms, half-open observation window
TICK = 100  # ms


def requests(rate, seed):
    # 西から南へ2秒間隔。東から西へ最小車頭時間1.8秒のシフト指数分布。
    # West to south every 2 s. East to west with shifted exponential headways.
    events = [(t, 1, 2) for t in range(1000, END, 2000)]
    if rate:
        rng = random.Random(7 * seed + rate)
        time = 1.0
        while True:
            time += 1.8 + rng.expovariate(1 / (3600 / rate - 1.8))
            if time >= END / 1000:
                break
            events.append((int(time * 10) * TICK, 3, 1))
    return sorted(events)


def prepare(path, rate, seed, layout="multilane"):
    def write(name, value):
        (path / name).write_text(value, encoding="ascii")

    (path / "signals").mkdir()
    # 右折側の車線選択と対向側の区間境界を分離する。
    # Isolate lane choice on the turn side from an upstream boundary opposite.
    west = "32" if layout == "multilane" else "11"
    others = "32" if layout in ("multilane", "mixed") else "11"
    split = layout == "split"
    network = (f"0,{west + others * 3},1,2,{5 if split else 3},4\n"
               f"1,{west},0\n2,{others},0\n3,{others},{5 if split else 0}\n4,{others},0\n")
    positions = "0,0,0,0\n1,-150,0,0\n2,0,-150,0\n3,150,0,0\n4,0,150,0\n"
    if split:
        network += "5,1111,0,3\n"
        positions += "5,40,0,0\n"
        write("signals/000005.msf", "0 86400000 100000 50000 50000\n")
        write("signals/000005.msa", "2\n" + "1 0 0 1 0 0\n" * 2)
    write("network.txt", network)
    write("mapPosition.txt", positions)
    write("signals/000000.msf", "0 86400000 100000 50000 50000\n")
    write("signals/000000.msa", "2\n" + "1 0 0 2 0 0 1 0 0 2 0 0\n" * 2)
    write("init.txt", "NUM_THREAD=1\nRUN_INFO_INTERVAL_MS=1000000\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
    # Southbound, eastbound, westbound. Count actual exits past the junction.
    east = "5,3,20" if split else "0,3,60"
    write("trafficCounter.txt", f"1,0,2,60,10000\n2,{east},10000\n3,0,1,60,10000\n")
    events = requests(rate, seed)
    write("fixedGenerateTable.txt", "".join(
        f"{t},{origin},{goal},20,0\n" for t, origin, goal in events))
    return events


def measure(path, rate, seed, events):
    seen = set()
    counts = {}
    missed = set()
    for index, (movement, origin) in enumerate(
            (("right", 1), ("missed_turn", 1), ("opposing", 3)), 1):
        file = path / "result" / "inst" / f"trcd{index:06d}.txt"
        times = []
        with file.open() as stream:
            for row in csv.reader(line for line in stream if not line.startswith("#")):
                if not row:
                    continue
                time, _, car, _, source, _, speed = row[:7]
                ms = int(time)
                if (int(source) != origin or car in seen or not math.isfinite(float(speed))
                        or not 0 <= ms <= END):
                    raise AssertionError(f"unexpected detector passage {row}")
                seen.add(car)
                times.append(ms)
                if movement == "missed_turn" and START <= ms < END:
                    missed.add(car)
        if (movement == "right" or (movement == "opposing" and rate)) and not times:
            raise AssertionError(f"missing traffic for {movement}")
        counts[movement] = sum(START <= ms < END for ms in times)
    if len(seen) > len(events) or (not rate and counts["opposing"]):
        raise AssertionError("inconsistent demand and passages")
    records, states = benchmark.outcomes(path, END)
    # 検知器の通過と実退出には時間差がある。終端で未確認の車両を分ける。
    # A late detector passage can precede an exit beyond the time window.
    confirmed = sum(records[car]["status"] == "unintended_exit"
                    and int(records[car]["actual_exit"]) == 3
                    for car in missed if car in records)
    return dict(seed=seed, opposing_demand_vph=rate, requests=len(events),
                outcomes_to_end=states, failure_reasons=benchmark.failure_reasons(path, END),
                requests_without_record=len(events) - len(records),
                missed_confirmed_by_end=confirmed,
                missed_without_record=len(missed - records.keys()),
                counts=counts, flow_vph={k: n * 3600000 / (END - START)
                                        for k, n in counts.items()})


def run(exe, rate, seed, layout="multilane"):
    with tempfile.TemporaryDirectory(prefix="turn-flow-") as tmp:
        path = Path(tmp).resolve()
        events = prepare(path, rate, seed, layout)
        benchmark.simulate(exe, path, END, seed, counters=True)
        return measure(path, rate, seed, events)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("solver", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    exe = args.solver.resolve()
    demand = ((0, 1), (600, 1), (600, 2), (900, 1), (900, 2))
    data = dict(start_ms=START, end_exclusive_ms=END, right_demand_vph=1800,
                cases=[run(exe, rate, seed) for rate, seed in demand],
                single_lane=[run(exe, rate, seed, "single") for rate, seed in demand],
                mixed=run(exe, 900, 1, "mixed"), split=run(exe, 900, 1, "split"))
    benchmark.report(data, args.output)


if __name__ == "__main__":
    main()
