"""Compare front crossings for short and long yellows on a straight approach."""
import argparse
from collections import Counter
import csv
from pathlib import Path
import tempfile

from benchmark_support import report, simulate


ONSET = 55300  # ms
N = 24
APPROACH = "000000000001"


def prepare(root, duration, logit, settings=()):
    def write(name, *lines):
        (root / name).write_text("\n".join(lines) + "\n", encoding="ascii")

    write("network.txt", "0,11,1", "1,11111111,0,3,2,4", "2,11,1", "3,11,1", "4,11,1")
    write("mapPosition.txt", "0,-700,0,0", "1,0,0,0", "2,250,0,0", "3,0,-200,0", "4,0,200,0")
    write("init.txt", "NUM_THREAD=1", "RUN_INFO_INTERVAL_MS=1000000",
          "SPEED_LIMIT_SECTION=80", "SPEED_LIMIT_INTERSECTION=80",
          "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true", f"FLAG_YELLOW_LOGIT={str(logit).lower()}", *settings)
    write("fixedGenerateTable.txt", *(f"{1000+2800*i},0,2,2-1,0" for i in range(N)))
    (root / "signals").mkdir()
    write("signals/000001.msf",
          f"0 86400000 300000 {ONSET} {duration} 20000 {300000-ONSET-duration-20000}")
    write("signals/000001.msa", "4", *(f"{a} 0 2 2 0 2 2 0 2 2 0 2" for a in (1, 3, 2, 1)))


def measure(root, duration):
    front = {}
    limited = set()
    peak = 0.
    with (root / "motion.csv").open() as f:
        for row in csv.DictReader(f):
            car = row["id"]
            peak = max(peak, -float(row["accel"]))
            if int(row["limits"]):
                limited.add(car)
            # 停止線の前端越線と中心進入は別の時刻。
            # The front can cross one or more ticks before the centre.
            room = float(row["room"]) - float(row["length"]) / 2
            if row["road"] != APPROACH or room < -1e-8:
                front.setdefault(car, int(row["ms"]))
    with (root / "result/routeObservations.csv").open() as f:
        trips = list(csv.DictReader(f))
    if (len(trips) != N or set(front) != {t["vehicle_id"] for t in trips}
            or any(t["actual_exit"] != "000002" or t["status"] != "exited" for t in trips)):
        raise AssertionError("each request must cross the line and exit at node 2")
    red = ONSET + duration
    counts = Counter("green" if t < ONSET else "yellow" if t < red else
                     "red" if t < red + 20000 else "restart" for t in front.values())
    return dict(front={k: counts[k] for k in ("green", "yellow", "red", "restart")},
                second_half_yellow=sum(ONSET + duration / 2 <= t < red for t in front.values()),
                limited_vehicles=len(limited), max_deceleration_mps2=peak)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--seeds", nargs="+", type=int, default=[1])
    parser.add_argument("--reaction-time", type=float, help="yellow decision time [s]")
    parser.add_argument("--headway-spread", type=float, help="headway half-width [s]")
    parser.add_argument("--start-delay", type=float, help="maximum green restart delay [s]")
    parser.add_argument("--clearance", action="store_true", help="enable yellow clearance checks")
    args = parser.parse_args()
    values = (("YELLOW_REACTION_TIME", args.reaction_time),
              ("DRIVER_HEADWAY_SPREAD_S", args.headway_spread),
              ("DRIVER_START_DELAY_MAX_S", args.start_delay))
    settings = [f"{name}={value}" for name, value in values if value is not None]
    if args.clearance:
        settings.append("FLAG_YELLOW_CLEARANCE=true")
    cases = []
    for logit in (False, True):
        for duration in (2400, 10000):
            for seed in args.seeds:
                with tempfile.TemporaryDirectory() as tmp:
                    root = Path(tmp)
                    prepare(root, duration, logit, settings)
                    simulate(args.driver, root, 160000, seed, trace=True)
                    cases.append(dict(logit=logit, yellow_ms=duration, seed=seed,
                                      **measure(root, duration)))
    data = dict(yellow_start_ms=ONSET, demand=N, cases=cases)
    if settings:
        data["settings"] = settings
    report(data, args.output)


if __name__ == "__main__":
    main()
