"""Single-lane generation, saturation and kinematic wave observations."""
import argparse
import csv
from pathlib import Path
import statistics
import tempfile

import benchmark_support as benchmark


N = 32
REQUESTS = [1000 + i * 500 for i in range(N)]
STEP = 100  # ms
GREEN = 175000
END = 280000
SPEED_EPS = 0.1  # m/s
DISCARD = 4
COUNTER_OFFSET = 0.01  # m upstream


def prepare(root, speed):
    def write(name, *lines):
        (root / name).write_text("\n".join(lines) + "\n", encoding="ascii")

    # 1車線の流入路を十分長くし、赤信号の列が発生点に届かないようにする。
    # Oversupply the origin. All vehicles can queue clear of the inlet.
    write("network.txt", "0,11,1", "1,1111,0,2", "2,11,1")
    write("mapPosition.txt", "0,-700,0,0", "1,0,0,0", "2,250,0,0")
    write("init.txt", "NUM_THREAD=1", "RUN_INFO_INTERVAL_MS=1000000", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
          f"SPEED_LIMIT_SECTION={speed}", f"SPEED_LIMIT_INTERSECTION={speed}")
    (root / "signals").mkdir()
    write("signals/000001.msf", f"0 86400000 {END} {GREEN} {END-GREEN}")
    write("signals/000001.msa", "2", "2 0 2 2 0 2", "1 0 2 2 0 2")
    write("fixedGenerateTable.txt", *(f"{t},0,2,2-1,0" for t in REQUESTS))
    write("inflowMonitor.txt", "1,0")
    write("trafficCounter.txt", f"1,0,1,-{COUNTER_OFFSET},10000")


def run(driver, root, speed):
    prepare(root, speed)
    benchmark.simulate(driver, root, END, trace=True, counters=True)


def read_counter(path):
    with path.open() as f:
        return list(csv.reader(line for line in f if not line.startswith("#")))


def headways(ticks):
    # 発進直後4台を除外し、5台目から最後までの通過間隔を測る。
    # Exclude the first four vehicles and measure successive times from rank 5.
    sample = ticks[DISCARD:]
    elapsed = sample[-1] - sample[0]
    if any(a >= b for a, b in zip(ticks, ticks[1:])):
        raise ValueError("expected increasing times in a single lane")
    n = len(sample) - 1
    return {"intervals": n, "mean_headway_s": elapsed / (1000 * n),
            "rate_veh_h_lane": 3600000 * n / elapsed}


def wave(events, ids):
    # 停止線を原点、進行方向を正とする。位置の時間に対する回帰勾配。
    # Fit centre position vs event time. Negative speed means upstream motion.
    ticks = [events[key][0] for key in ids]
    t = [ms / 1000 for ms in ticks]
    x = [events[key][1] for key in ids]
    t0 = statistics.mean(t)
    x0 = statistics.mean(x)
    slope = sum((a - t0) * (b - x0) for a, b in zip(t, x)) / sum((a - t0)**2 for a in t)
    return {"first_s": t[0], "last_s": t[-1], "first_to_last_s": (ticks[-1] - ticks[0]) / 1000,
            "speed_kmh": 3.6 * slope}


def measure(root, speed):
    result = root / "result"
    inlet = read_counter(result / "inst/iflw000001.txt")
    passes = read_counter(result / "inst/trcd000001.txt")
    ids = [r[5] for r in inlet]
    scheduled = [int(r[2]) for r in inlet]
    admitted = [int(r[0]) for r in inlet]
    crossed = [int(r[0]) for r in passes]
    with (result / "routeObservations.csv").open() as f:
        trips = list(csv.DictReader(f))
    if (sorted(scheduled) != REQUESTS or len(set(ids)) != N
            or [r[2] for r in passes] != ids
            or sorted(r["vehicle_id"] for r in trips) != sorted(ids)
            or any(r["status"] != "exited" or r["actual_exit"] != "000002" for r in trips)):
        raise ValueError("each request must enter, pass in lane order and exit at node 2")
    if crossed[0] < GREEN or any(t < g for t, g in zip(admitted, scheduled)):
        raise ValueError("invalid signal or generation timing")

    # Monitor records can arrive out of generation order. Compare raw times
    # rather than interpreting an unsigned generation interval as a delay.
    waits = [entry - request for entry, request in zip(admitted, scheduled)]

    # 発生直後の低速を除き、青直前まで続いた停止区間と青後の発進を計測。
    # The last continuous stop before green excludes initial low-speed ticks
    # at the origin. Threshold crossings are observed at completed ticks.
    stop, release, queue = {}, {}, {}
    with (root / "motion.csv").open() as f:
        for r in csv.DictReader(f):
            if r["road"] != "000000000001":
                continue
            key, t = r["id"], int(r["ms"])
            x = -float(r["room"])
            moving = float(r["speed"]) >= SPEED_EPS
            if t < GREEN:
                if moving:
                    stop.pop(key, None)
                else:
                    stop.setdefault(key, (t, x))
                    if t == GREEN - STEP:
                        queue[key] = -x + float(r["length"]) / 2
            elif moving:
                release.setdefault(key, (t, x))
    if set(queue) != set(ids) or set(release) != set(ids):
        raise ValueError("a fully stopped queue and all restarts are needed to measure both waves")

    return {
        "speed_limit_kmh": speed, "requested": N, "admitted": len(inlet),
        "passed": len(passes), "exited": len(trips),
        "origin": {**headways(admitted),
                   "mean_wait_s": statistics.mean(waits) / 1000,
                   "generation_order_reversals": sum(a > b for a, b in zip(scheduled, scheduled[1:]))},
        "discharge": {**headways(crossed),
                      "green_to_first_pass_s": (crossed[0] - GREEN) / 1000,
                      "green_to_last_pass_s": (crossed[-1] - GREEN) / 1000},
        "queue": {"vehicles_at_red_end": len(queue), "tail_at_red_end_m": max(queue.values()),
                  "stopping_wave": wave(stop, ids), "restart_wave": wave(release, ids),
                  "green_to_last_restart_s": (max(t for t, _ in release.values()) - GREEN) / 1000},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path, help="path to traffic-integrity-driver")
    parser.add_argument("--output", type=Path, help="also save the measurements to JSON")
    args = parser.parse_args()
    driver = args.driver.resolve()
    results = []
    for speed in (40, 60, 80):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            run(driver, root, speed)
            results.append(measure(root, speed))
    # 容量の合否範囲は設定せず、各時刻を100 ms単位で記録する。
    # Report the observed rates without setting calibration tolerances.
    metrics = {"seed": 1, "tick_ms": STEP, "event_resolution_ms": STEP,
               "discard_first": DISCARD, "counter_upstream_m": COUNTER_OFFSET,
               "green_ms": GREEN, "request_interval_ms": REQUESTS[1] - REQUESTS[0],
               "stopped_below_mps": SPEED_EPS, "cases": results}
    benchmark.report(metrics, args.output)


if __name__ == "__main__":
    main()
