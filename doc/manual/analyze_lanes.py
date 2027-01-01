"""Report exit-lane cohorts and traversal order from directed lnfd monitors."""
import argparse
from bisect import bisect_left
from collections import defaultdict
import csv
from itertools import groupby
from pathlib import Path
import re
import sys
from typing import NamedTuple


class Passage(NamedTuple):
    entry: int
    exit: int
    vehicle: str
    lane: str


def read_link(path, include=None):
    """Use the monitor's direction, not the vehicle's origin and destination."""
    with path.open(encoding="utf-8-sig") as stream:
        header = re.fullmatch(r"#section\[(\d{6})(\d{6})\], is_up\(([01])\)",
                              stream.readline().strip())
        if not header or header[1] >= header[2]:
            raise ValueError(f"{path}: expected a directed lnfd header")
        start, end = header[1], header[2]
        if header[3] == "0":
            start, end = end, start
        rows = []
        for n, line in enumerate(stream, 2):
            if line.startswith("#") or not line.strip():
                continue
            fields = line.strip().split(",")
            if len(fields) != 9 or not all(fields[i].isdigit() for i in (0, 1, 2, 6)):
                raise ValueError(f"{path}:{n}: expected an lnfd passage")
            t, duration = int(fields[0]), int(fields[6])
            if t < duration:
                raise ValueError(f"{path}:{n}: negative entry time")
            if include is None or fields[2] in include:
                rows.append(Passage(t - duration, t, fields[2], fields[1]))
    return start, end, rows


def cohorts(approach, outgoing):
    start, via, visits = read_link(approach)
    by_car = defaultdict(list)
    for v in visits:
        by_car[v.vehicle].append(v)
    # 実際の次の単路への流入で分ける。車両の最終目的地は使わない。
    # Match the first observed departure from the junction after each visit.
    destinations = set()
    departures = defaultdict(list)
    for path in outgoing:
        origin, end, rows = read_link(path, by_car)
        if origin != via or end in destinations:
            raise ValueError(f"{path}: expected a distinct outgoing link from {via}")
        destinations.add(end)
        for v in rows:
            departures[v.vehicle].append((v.entry, end))

    groups = defaultdict(list)
    for car, trips in by_car.items():
        trips.sort()
        exits = sorted(departures[car])
        for i, trip in enumerate(trips):
            following = trips[i + 1] if i + 1 < len(trips) else None
            if following and (following.entry < trip.exit or following.entry == trip.entry):
                raise ValueError(f"{car}: overlapping or duplicate visits")
            to = ""
            if outgoing:
                j = bisect_left(exits, (trip.exit, ""))
                if j == len(exits) or (following and exits[j][0] >= following.entry):
                    raise ValueError(f"{car} at {trip.exit}: missing outgoing passage")
                if j + 1 < len(exits) and exits[j + 1][0] == exits[j][0]:
                    raise ValueError(f"{car} at {trip.exit}: ambiguous outgoing passage")
                to = exits[j][1]
            groups[start, via, to, trip.lane].append(trip)
    return groups


def inversions(visits):
    """Count strictly earlier entrants exiting strictly later, in O(n log n)."""
    ranks = {t: i for i, t in enumerate(sorted({v.exit for v in visits}), 1)}
    tree = [0] * (len(ranks) + 1)
    seen = 0
    for _, batch in groupby(sorted(visits), key=lambda v: v.entry):
        # 同時流入は一括で照会してから登録する。流出時刻が同じ車も除く。
        # Query the entire tie group before updating the exit-time Fenwick tree.
        tied = list(batch)
        for v in tied:
            count = seen
            i = ranks[v.exit]
            while i:
                count -= tree[i]
                i -= i & -i
            yield v, count
        for v in tied:
            seen += 1
            i = ranks[v.exit]
            while i < len(tree):
                tree[i] += 1
                i += i & -i


def report(groups, args, stream):
    writer = csv.writer(stream, lineterminator="\n")
    fields = ["from_id", "via_id", "to_id", "exit_lane"]
    if args.details:
        writer.writerow(fields + ["vehicle_id", "entry_ms", "exit_ms", "earlier_exiting_later"])
    else:
        writer.writerow(fields + ["start_ms", "end_ms", "at_start", "entered", "discharged",
                                  "at_end", "retained", "inverted_pairs", "max_inversions"])
    end = args.end_ms
    if end is None:
        end = 1 + max((v.exit for g in groups.values() for v in g), default=-1)
    for key, visits in sorted(groups.items()):
        ranked = sorted(inversions(visits), key=lambda row: (row[0].exit, row[0]))
        if args.details:
            for v, count in ranked:
                if args.start_ms <= v.exit < end:
                    writer.writerow((*key, v.vehicle, v.entry, v.exit, count))
            continue
        entries = sorted(v.entry for v in visits)
        exits = [v.exit for v, _ in ranked]
        lo = bisect_left(entries, args.start_ms)
        left = bisect_left(exits, args.start_ms)
        for start in range(args.start_ms, end, args.window_ms):
            stop = min(start + args.window_ms, end)
            hi = bisect_left(entries, stop)
            right = bisect_left(exits, stop)
            batch = ranked[left:right]
            stayed = lo - left - sum(v.entry < start for v, _ in batch)
            writer.writerow((*key, start, stop, lo - left, hi - lo, right - left, hi - right,
                             stayed, sum(n for _, n in batch), max((n for _, n in batch), default=0)))
            lo, left = hi, right


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("approach", type=Path, help="one directed lnfd file, complete run")
    cli.add_argument("--outgoing", nargs="+", default=[], type=Path,
                     help="all outgoing lnfd files to separate downstream movements")
    cli.add_argument("--start-ms", type=int, default=0, help="inclusive start (default 0)")
    cli.add_argument("--end-ms", type=int, help="exclusive end (default last exit + 1)")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--window-ms", type=int, default=60000, help="window width (default 60000)")
    mode.add_argument("--details", action="store_true", help="one row per approach exit")
    args = cli.parse_args()
    if args.window_ms <= 0 or args.start_ms < 0 or (args.end_ms is not None and args.end_ms <= args.start_ms):
        cli.error("expected positive window and 0 <= start < end")
    try:
        report(cohorts(args.approach, args.outgoing), args, sys.stdout)
    except (OSError, ValueError) as exc:
        cli.error(str(exc))


if __name__ == "__main__":
    main()
