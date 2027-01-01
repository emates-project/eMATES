"""共有出口の放流と制動 / Measure discharge and braking at a shared exit."""
import argparse
from collections import Counter
import csv
from itertools import combinations, groupby
import math
from pathlib import Path
import tempfile

import benchmark_support as benchmark
from traffic_integrity import overlap

STEP = 100
END = 100000


def prepare(p, delay, *, separate=False, count=1):
    (p / "intersection").mkdir()
    (p / "network.txt").write_text(
        "0,11,1\n1,111211,0,2,3\n2,21,1\n3,11,1\n" if separate else
        "0,11,1\n1,111111,0,2,3\n2,11,1\n3,11,1\n")
    (p / "mapPosition.txt").write_text(
        "0,-120,0,0\n1,0,0,0\n2,120,0,0\n3,0,120,0\n")
    (p / "intersection/000001.txt").write_text(
        "0,101\n200,102\n100,1\n0,201\n100,201\n200,1\n" if separate else
        "0,101\n200,101\n100,1\n0,201\n100,201\n200,1\n")
    (p / "unsignalizedIntersection.txt").write_text("1\n")
    (p / "init.txt").write_text(
        "NUM_THREAD=1\nRUN_INFO_INTERVAL_MS=1000000\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
    events = sorted((4000 + i * 5000 + (delay if origin == 3 else 0), origin)
                    for i in range(count) for origin in (0, 3))
    (p / "fixedGenerateTable.txt").write_text("".join(
        f"{t},{origin},2,20,0\n" for t, origin in events))


def measure(p, n):
    limits, causes, entered, departed = {}, Counter(), {}, {}
    braking, previews, contacts = set(), set(), set()
    peak = 0.
    with (p / "motion.csv").open() as f:
        for ms, group in groupby(csv.DictReader(f), lambda row: int(row["ms"])):
            batch = list(group)
            for row in batch:
                v = row["id"]
                if row["road"] == "000001":
                    entered.setdefault(v, ms)
                if row["road"] == "000001000002":
                    departed.setdefault(v, ms)
                if row["merge_preview"] == "1":
                    previews.add(v)
                decel = -float(row["accel"])
                if not math.isfinite(decel):
                    raise AssertionError("non-finite acceleration")
                peak = max(decel, peak)
                if decel > float(row["brake_limit_mps2"]) + 1e-6:
                    braking.add(v)
                delta = int(row["limits"]) - limits.get(v, 0)
                if delta not in (0, 1):
                    raise AssertionError("nonconsecutive motion trace")
                if delta:
                    causes["|".join(k.split(":")[0] for k in row["bound"].split("|"))
                           or "unmatched"] += 1
                limits[v] = int(row["limits"])
            for a, b in combinations(batch, 2):
                if overlap(a, b):
                    contacts.add(tuple(sorted((a["id"], b["id"]))))
    records, states = benchmark.outcomes(p, END)
    if (len(records) != n or set(entered) != set(records) or set(departed) != set(records)
            or states["exited"] != n or any(r["actual_exit"] != "000002" for r in records.values())):
        raise AssertionError("missing or incorrect exit")
    if any(departed[k] <= entered[k] for k in entered):
        raise AssertionError("discharge must follow junction entry")
    t = sorted(departed.values())
    return dict(exits=n, passages=[dict(vehicle=k, entry_ms=entered[k], exit_ms=departed[k])
                                  for k in sorted(entered, key=departed.get)],
                discharge_vph=(n-1) * 3600000 / (t[-1]-t[0]) if n > 2 and t[-1] > t[0] else None,
                discharge_headways_ms=[b-a for a, b in zip(t, t[1:])],
                clipped_ticks=causes, preview_vehicles=len(previews), braking_vehicles=len(braking),
                overlap_pairs=len(contacts), peak_decel_mps2=peak)


def run(driver, delay, separate=False, count=1, *, approach=False):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        prepare(p, delay, separate=separate, count=count)
        if approach:
            (p / "mapPosition.txt").write_text(
                "0,-120,0,0\n1,0,0,0\n2,120,0,0\n3,-50,108,0\n")
        benchmark.simulate(driver, p, END + STEP, trace=True, approach=approach)
        return dict(delay_ms=delay, separate=separate, aligned=approach, **measure(p, count * 2))


def catch_up(driver, delay):
    # 支線の右折車と本線の直進車を自然発生させる。位置・速度の上書きなし。
    # A slow right turn precedes a fast through car. No forced positions or speeds.
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        (p / "network.txt").write_text("0,11,1\n1,111111,3,2,0\n2,11,1\n3,11,1\n")
        (p / "mapPosition.txt").write_text(
            "0,-400,0,0\n1,0,0,0\n2,400,0,0\n3,-153,-128.5,0\n")
        (p / "init.txt").write_text(
            "NUM_THREAD=1\nFLAG_OUTPUT_RUN_INFO=false\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n"
            "SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n")
        (p / "speedLimit.txt").write_text("3,1,20\n")
        (p / "vehicleFamily.txt").write_text("2-1,4.8,2,1.5,0,3,-5,1,0,0\n")
        (p / "fixedGenerateTable.txt").write_text(
            f"10000,3,2,2-1,0\n{10000+delay},0,2,2-1,0\n")
        (p / "signals").mkdir()
        (p / "signals/000001.msf").write_text("0 86400000 120000 120000\n")
        (p / "signals/000001.msa").write_text("1\n1 0 2 2 0 2 1 0 2\n")
        benchmark.simulate(driver, p, END + STEP, trace=True)
        stats = measure(p, 2)
        turn, through = stats["passages"]
        with (p / "motion.csv").open() as f:
            rows = [r for r in csv.DictReader(f) if r["id"] == through["vehicle"]
                    and turn["entry_ms"] <= int(r["ms"]) <= through["exit_ms"]]
        if not rows or rows[0]["road"] != "000000000001":
            raise AssertionError("expected the through car to follow the turn")
        preview = [int(r["ms"]) for r in rows if r["merge_preview"] == "1"]
        # 最終予告から合流判定または通常追従に移るまでの空白も数える。
        # Include any gap from the last cue until merge or normal following takes over.
        preview.append(min(turn["exit_ms"], through["entry_ms"]) + STEP)
        return dict(delay_ms=delay, separate=False, aligned=False, catch_up=True,
                    min_through_mps=min(float(r["speed"]) for r in rows),
                    preview_gap_ms=max((b-a-STEP for a, b in zip(preview, preview[1:])), default=0),
                    **stats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    cases = [run(args.driver, d) for d in (-3000, -1500, -500, 0, 500, 1500, 3000)]
    cases += [run(args.driver, 0, separate=True), run(args.driver, 0, count=8)]
    aligned = run(args.driver, 0, approach=True)
    if (not aligned["preview_vehicles"] or aligned["braking_vehicles"]
            or aligned["overlap_pairs"] or aligned["clipped_ticks"]):
        raise AssertionError(aligned)
    if cases[-2]["preview_vehicles"]:
        raise AssertionError("prediction across separate exit lanes")
    close = catch_up(args.driver, 13500)
    clear = catch_up(args.driver, 16000)
    for case in (close, clear):
        if (case["braking_vehicles"] or case["overlap_pairs"] or case["clipped_ticks"]
                or case["min_through_mps"] <= 0):
            raise AssertionError(case)
    # 旧版は予告が1.4秒途切れ、合流直後に前車との移動制限が2回発動した。
    # Previously a 1.4 s preview loss led to two front clips just after merging.
    if (close["preview_vehicles"] != 1 or close["preview_gap_ms"] > 500
            or close["discharge_headways_ms"][0] > 3000):
        raise AssertionError(close)
    if clear["preview_vehicles"]:
        raise AssertionError(clear)
    benchmark.report(cases + [aligned, close, clear], args.output)


if __name__ == "__main__":
    main()
