"""Measure direct outgoing lane choice with a queue and a legal return route."""

import argparse
import csv
from collections import Counter
from itertools import product
from pathlib import Path
from statistics import mean
from tempfile import TemporaryDirectory

from benchmark_support import outcomes, report, simulate
from lane_horizon import events
from lane_preparation import prepare


END_MS = 500000
DEMAND = 75


def run(exe, family, seed, fanout, direct=None, *, dynamic=False, varied=False):
    # 0 -> 1 -> 7 -> 2 -> 4. Only the right lane from 7 can turn at 2.
    # The other lane has a legal return via 3 -> 6 -> 5 -> 1.
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        span = 700
        prepare(root, "right", span, family, 50, 4, True)
        (root / "network.txt").write_text(
            "0,22,1\n1,222211,0,7,5\n2,221111,7,4,3\n3,1111,2,6\n"
            "4,11,2\n5,1111,1,6\n6,1111,3,5\n7,2222,1,2\n")
        with (root / "mapPosition.txt").open("a") as f:
            f.write(f"6,{span + 300},300,0\n7,170,0,0\n")
        (root / "unsignalizedIntersection.txt").write_text("1\n3\n5\n6\n7\n")
        (root / "intersection/000001.txt").write_text(
            "0,103\n1,102\n100,3\n100,201\n101,2\n200,102\n")
        # At 7 lane order is preserved, or either approach can reach either lane.
        connectors = "0,103\n0,102\n1,103\n1,102\n" if fanout else "0,103\n1,102\n"
        (root / "intersection/000007.txt").write_text(connectors + "100,3\n101,2\n")
        signals = root / "signals"
        signals.mkdir()
        (signals / "000002.msf").write_text("0 86400000 600000 210000 390000\n")
        (signals / "000002.msa").write_text("2\n2 0 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
        (root / "fixedGenerateTable.txt").write_text(
            "".join(f"{1000 + i * 1500},0,4,{family},0\n" for i in range(DEMAND)))
        with (root / "init.txt").open("a") as f:
            f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                    "FLAG_TRACE_LANE_LOOKAHEAD=true\n")
            f.write(f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n")
            if varied:
                f.write("DRIVER_HEADWAY_SPREAD_S=0.14\nFLAG_OUTPUT_MOTION_DIAGNOSTICS=true\n")
            if direct is not None:
                f.write(f"FLAG_PREFER_DIRECT_TURN_LANES={str(direct).lower()}\n")
        extra = ["-g", "-m"]
        if family == "8-1":
            extra.append("--gen-ev")
        log = simulate(exe, root, END_MS, seed, extra=extra)
        if varied:
            with (root / "result/motionDiagnostics.csv").open() as f:
                for r in csv.DictReader(f):
                    if r["bound"] == "front" and r["clearance_limited"] == r["excess"] == "1":
                        raise AssertionError(("forced braking behind a vehicle", r))
        records, counts = outcomes(root, END_MS)
        if counts != {"exited": DEMAND} or "enters intersection while lane changing" in log:
            raise AssertionError(("unexpected exits or interrupted lane change", counts))
        failures = ("goal_changes", "prohibited_entries", "search_failures", "relaxed_choices")
        for r in records.values():
            if (r["vehicle_type"] != family or r["actual_exit"] != "000004"
                    or any(r[k] != "0" for k in failures)):
                raise AssertionError(r)
        path, shifts = events(log, "lane_traversal"), events(log, "lane_shift")
        arrivals = [r["vehicle"] for r in path if r["via"] == "000002" and r["actual"] == "000004"]
        if sorted(arrivals) != sorted(records) or any(s["event"] == "abort" for s in shifts):
            raise AssertionError("missing turn or aborted shift")

        def moves(event):
            return Counter((s["vehicle"], s["section"]) for s in shifts if s["event"] == event)

        if moves("start") != moves("finish"):
            raise AssertionError("unfinished lane change")
        starts = Counter(s["section"] for s in shifts if s["event"] == "start")
        stats = dict(family=family, seed=seed, fanout=fanout, direct=direct,
                     exited=counts["exited"], starts=dict(starts),
                     missed=sum(r["missed"] == "1" for r in path),
                     revisits=len({r["vehicle"] for r in path if "repeat_of" in r}),
                     mean_trip_s=mean(int(r["recorded_ms"]) - int(r["start_ms"])
                                      for r in records.values()) / 1000.)
        return stats, (path, shifts, records)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    results = []
    for family, seed, fanout in product(("2-1", "8-1"), (1, 2), (False, True)):
        case = args.exe, family, seed, fanout
        baseline, off = run(*case, False)
        selected, on = run(*case, True)
        results.extend((baseline, selected))
        if fanout:
            if off == on or selected["missed"] or selected["revisits"]:
                raise AssertionError(("direct lane preference ineffective", baseline, selected))
            if selected["starts"].get("000002000007"):
                raise AssertionError(("unnecessary downstream merge", selected))
        elif off != on:
            raise AssertionError(("changed a lane-preserving approach", case))

        if seed == 1:
            if run(*case)[1] != off:
                raise AssertionError(("default settings changed", case))
            if run(*case, dynamic=True)[1] != run(*case, True, dynamic=True)[1]:
                raise AssertionError(("dynamic planning changed", case))
    # 追従時隔に個人差を与え、待ち行列への接近と分岐車線選択を分けて確認。
    # Vary the drivers' headways in a queue. Exercise both the mandatory
    # shift and its direct-lane control, keeping the benchmark output stable.
    for direct in (False, True):
        run(args.exe, "2-1", 2, True, direct, varied=True)
    report(results, args.output)


if __name__ == "__main__":
    main()
