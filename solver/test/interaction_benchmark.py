"""Data1 で分岐と矢印終了を計測 / Observe fork conflicts and arrow termination."""
import argparse
from collections import Counter
import csv
from itertools import groupby
import math
from pathlib import Path
import random
import shutil
import tempfile

import benchmark_support as benchmark
from traffic_integrity import overlap


END = 600000
STEP = 100
DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"


def prepare(directory, seed, warning):
    # 同一需要を使い、対照条件でも全赤を維持する。
    # Keep the same demand and all-red duration in both timing plans.
    (directory / "signals").mkdir()
    for name in ("network.txt", "mapPosition.txt", "signals/default.msf",
                 "signals/defaultInter4.msa"):
        shutil.copyfile(DATA / name, directory / name)
    if warning:
        msa = directory / "signals/defaultInter4.msa"
        states = msa.read_text().splitlines()
        msf = directory / "signals/default.msf"
        times = list(map(int, msf.read_text().split()))
        if (states[0] != "8" or times[2:] != [140000] + [45000, 10000, 10000, 5000] * 2
                or states[4].split() != states[8].split()
                or states[4].split() != ["2", "0", "2"] * 4):
            raise ValueError("review the Data1 signal plans before inserting yellow")
        msa.write_text("10\n" + "".join(states[i] + "\n"
                                         for i in (1, 2, 3, 2, 4, 5, 6, 7, 6, 8)))
        phases = [45000, 10000, 10000, 3000, 5000] * 2
        msf.write_text(" ".join(map(str, times[:2] + [sum(phases)] + phases)) + "\n")
    (directory / "init.txt").write_text("NUM_THREAD=1\nRUN_INFO_INTERVAL_MS=1000000\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
    rng = random.Random(seed * 1000 + 900)
    events = []
    for origin in range(1, 5):
        t = 1.
        while True:
            t += rng.expovariate(900 / 3600)
            if t * 1000 >= END - 10000:
                break
            delta = rng.choices([1, 2, 3], [20, 60, 20])[0]
            events.append((int(t * 10) * STEP, origin, (origin - 1 + delta) % 4 + 1))
    (directory / "fixedGenerateTable.txt").write_text("".join(
        f"{t},{origin},{goal},20,0\n" for t, origin, goal in sorted(events)))
    return events


def lane_pair(a, b):
    # Data1 の内部接続点は 90xx。初回に重なった位置で分類する。
    # Data1 internal connectors use 90xx. Classify each pair at first contact.
    if a["road"] != b["road"] or len(a["road"]) != 12:
        return "other"
    x, y = a["lane"], b["lane"]
    if x == y:
        return "same_lane"
    if x[:4] == y[:4] and x.startswith("90"):
        return "two_branches"
    if ((x[-4:] == y[:4] and y.startswith("90")) or
            (y[-4:] == x[:4] and x.startswith("90"))):
        return "stem_and_branch"
    return "parallel"


def measure(path):
    ids, braking, pairs = set(), set(), set()
    contacts, sites = Counter(), Counter()
    last = 0
    peak = 0.
    with path.open() as stream:
        for ms, batch in groupby(csv.DictReader(stream), lambda r: int(r["ms"])):
            if ms <= last or ms % STEP:
                raise AssertionError("invalid time sequence")
            last = ms
            cars = []
            for row in batch:
                car = row["id"]
                ids.add(car)
                decel = -float(row["accel"])
                if not math.isfinite(decel):
                    raise AssertionError("invalid acceleration")
                peak = max(peak, decel)
                if decel > 5.05 and car not in braking:
                    braking.add(car)
                    sites[row["lane"]] += 1
                x, y = float(row["px"]), float(row["py"])
                radius = math.hypot(float(row["length"]), float(row["width"])) / 2
                cars.append((x, y, radius, row))
            cars.sort(key=lambda r: r[0])
            largest = max(r[2] for r in cars)
            for i, (x, y, radius, a) in enumerate(cars):
                for j in range(i + 1, len(cars)):
                    xx, yy, other, b = cars[j]
                    if xx - x > radius + largest:
                        break
                    if abs(yy - y) > radius + other:
                        continue
                    key = tuple(sorted((a["id"], b["id"])))
                    if key not in pairs and overlap(a, b, tolerance_m=0.05):
                        pairs.add(key)
                        contacts[lane_pair(a, b)] += 1
    if not ids or last < END - 10000:
        raise AssertionError("missing Data1 trace")
    return dict(vehicles=len(ids), pairs=len(pairs), pairs_by_first_site=contacts,
                braking_vehicles=len(braking), first_braking_lane=sites,
                max_deceleration_mps2=peak)


def run(driver, seed, warning):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        events = prepare(root, seed, warning)
        # The driver reserves the final tick for batch finalization.
        benchmark.simulate(driver, root, END + STEP, seed, trace=True)
        records, states = benchmark.outcomes(root, END)
        # 予定発生から指定先への退出まで。未達は計測終了で打ち切る。
        # Count waiting at the origin. Censor unsuccessful trips at the horizon.
        total_ms = sum(END - t for t, _, _ in events)
        total_ms -= sum(END - int(row["recorded_ms"]) for row in records.values()
                        if row["status"] == "exited" and row["actual_exit"] == row["requested_goal"])
        return dict(seed=seed, requests=len(events), cycle_s=146 if warning else 140,
                    outcomes_to_end=states, failure_reasons=benchmark.failure_reasons(root, END),
                    restricted_mean_s=total_ms / len(events) / 1000,
                    post_arrow_yellow_s=3 if warning else 0, all_red_s=5,
                    **measure(root / "motion.csv"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()
    results = [run(args.driver.resolve(), args.seed, enabled) for enabled in (False, True)]
    benchmark.report(results, args.output)


if __name__ == "__main__":
    main()
