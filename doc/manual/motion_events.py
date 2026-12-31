"""Stream contiguous excess-braking events from motionDiagnostics.csv."""
import csv
from itertools import groupby
import sys


def events(rows):
    # 途中で信号や制約が変わっても同じ車の連続した超過は1件。
    # Keep phase/bound changes within one event. Drop inactive cars each tick.
    active = {}
    for time, batch in groupby(rows, lambda r: int(r["time_ms"])):
        current = {}
        for r in batch:
            if r["excess"] != "1":
                continue
            car = r["vehicle_id"]
            e = active.pop(car, None)
            if e and e["last_ms"] + int(r["step_ms"]) != time:
                yield e
                e = None
            if not e:
                e = dict(vehicle_id=car, first_ms=time, ticks=0)
            e["last_ms"] = time
            e["ticks"] += 1
            a = -float(r["actual_mps2"])
            if a > e.get("peak_mps2", 0):
                e.update(peak_mps2=a, peak_ms=time)
                for key in ("road_id", "node_id", "turn", "stop_room_m", "main", "sub",
                            "decision", "bound", "bound_source", "clearance_limited",
                            "boundary_limited"):
                    e[key] = r[key]
            current[car] = e
        yield from active.values()
        active = current
    yield from active.values()


if __name__ == "__main__":
    out = csv.DictWriter(sys.stdout, fieldnames=(
        "vehicle_id", "first_ms", "last_ms", "ticks", "peak_mps2", "peak_ms",
        "road_id", "node_id", "turn", "stop_room_m", "main", "sub", "decision",
        "bound", "bound_source", "clearance_limited", "boundary_limited"),
        lineterminator="\n")
    out.writeheader()
    with open(sys.argv[1], newline="") as f:
        out.writerows(events(csv.DictReader(f)))
