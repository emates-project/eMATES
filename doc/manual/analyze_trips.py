"""1 回分のトリップと経路観測を集計する。Summarize trips and observations for one run."""

import argparse
import csv
import json
import math
from pathlib import Path


HEADER = (
    "vehicle_id,vehicle_type,start_ms,recorded_ms,requested_origin,"
    "requested_waypoints,requested_goal,final_goal,actual_exit,status,"
    "search_failures,goal_changes,relaxed_choices,prohibited_entries"
).split(",")
EXIT_STATUSES = ("exited", "unintended_exit")
STATUSES = EXIT_STATUSES + ("stranded", "unfinished", "interrupted", "routing_failed")


def natural(value):
    if not (value.isascii() and value.isdecimal()):
        raise ValueError("expected a nonnegative integer, got {!r}".format(value))
    return int(value)


def rows(path, header=None):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.reader(stream, strict=True)
        if header is not None and next(reader, None) != header:
            raise ValueError("{}: unexpected header".format(path.name))
        for row in reader:
            if row:
                yield "{}:{}".format(path.name, reader.line_num), row


def observations(directory):
    result = {}
    for where, row in rows(directory / "routeObservations.csv", HEADER):
        if len(row) != len(HEADER):
            raise ValueError("{}: expected {} fields".format(where, len(HEADER)))
        obs = dict(zip(HEADER, row))
        vehicle, status = obs["vehicle_id"], obs["status"]
        if not vehicle or vehicle in result:
            raise ValueError("{}: missing or duplicate vehicle ID".format(where))
        if status not in STATUSES or (status in EXIT_STATUSES) != bool(obs["actual_exit"]):
            raise ValueError("{}: inconsistent exit/status".format(where))
        if not obs["start_ms"] and status != "routing_failed":
            raise ValueError("{}: missing insertion time".format(where))
        if not all(obs[key] for key in ("vehicle_type", "requested_origin",
                                        "requested_goal", "final_goal")):
            raise ValueError("{}: missing vehicle type or OD".format(where))
        # 旧版では目標外の退出も exited。Compare the final goal even for older runs.
        if status == "exited" and obs["actual_exit"] != obs["final_goal"]:
            obs["status"] = "unintended_exit"
        elif status == "unintended_exit" and obs["actual_exit"] == obs["final_goal"]:
            raise ValueError("{}: inconsistent exit/status".format(where))
        for key in ("recorded_ms", *HEADER[10:]):
            natural(obs[key])
        result[vehicle] = obs
    return result


def charging_times(row, first, last):
    """最終訪問の時刻と全訪問の合計を検査する。Check last stop and trip totals."""
    entry, start, end, travel, total, wait, service, stay = map(natural, row[5:13])
    soc = float(row[17])
    if not 0 <= soc <= 1 or row[18] not in ("0", "1") or total != last - first:
        raise ValueError("invalid SOC, information flag or total duration")
    if not row[16]:
        if entry or start or end or wait or service or stay or travel != total:
            raise ValueError("CS times without a station")
        return 0, 0
    # 旧版の普通CSは終了時刻なし。Older normal-station rows can lack an end.
    if not end:
        return None
    # Earlier waits and sessions must fit before the last admission. At a
    # destination, removal can be later than the final battery update.
    earlier = wait + service - (end - entry)
    if not (first <= entry <= start <= end <= last and wait >= start - entry
            and service >= end - start and earlier <= entry - first
            and wait + service <= stay <= total and travel == total - stay
            and stay - (wait + service) <= last - end):
        raise ValueError("inconsistent CS times")
    return wait, service


def add_trip(counts, obs, row):
    if len(row) not in (8, 19):
        raise ValueError("expected 8 or 19 fields")
    if not obs or not obs["start_ms"]:
        raise ValueError("missing observation or duplicate trip")
    ev_record = len(row) == 19
    origin, goal, length = row[13:16] if ev_record else row[5:8]
    distance = float(length)
    if not math.isfinite(distance) or distance < 0:
        raise ValueError("invalid distance")
    if (row[1], row[2], origin, goal) != (obs["vehicle_type"], obs["start_ms"],
                                        obs["requested_origin"], obs["final_goal"]):
        raise ValueError("vehicle type, start or OD mismatch")
    first, last = natural(row[2]), natural(obs["recorded_ms"])
    if natural(row[4]) != last - first:
        raise ValueError("elapsed time mismatch")

    status = obs["status"]
    if status in EXIT_STATUSES or (status == "stranded" and ev_record):
        if natural(row[3]) != last:
            raise ValueError("inconsistent removal")
    elif row[3] != "******" or ev_record:
        raise ValueError("expected an 8-field trip with ******")

    counts["trips"] += 1
    counts["completed" if status == "exited" else status] += 1
    if status == "exited":
        counts["reached_goal"] += int(obs["actual_exit"] == obs["requested_goal"])
    if ev_record:
        times = charging_times(row, first, last)
        if status == "exited":
            counts["ev_completed"] += 1
            if times is None:
                counts["missing_cs_end"] += 1
            elif times[1] > 0:
                counts["charged"] += 1
                counts["wait_ms"] += times[0]
                counts["service_ms"] += times[1]


def summarize(directory):
    remaining = observations(directory)
    counts = dict.fromkeys(("trips", "completed", "reached_goal", "ev_completed",
                            "unintended_exit", "unfinished", "interrupted", "stranded", "routing_failed",
                            "pre_entry", "charged", "missing_cs_end", "wait_ms",
                            "service_ms"), 0)
    for where, row in rows(directory / "vehicleTrip.txt"):
        try:
            add_trip(counts, remaining.pop(row[0], None), row)
        except ValueError as error:
            raise ValueError("{} ({}): {}".format(where, row[0], error)) from error
    for vehicle, obs in remaining.items():
        if obs["start_ms"]:
            raise ValueError("missing trip for {}".format(vehicle))
        counts["pre_entry"] += 1
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("result_dir", type=Path, help="結果ディレクトリ / result directory")
    args = parser.parse_args()
    try:
        print(json.dumps(summarize(args.result_dir), sort_keys=True))
    except (OSError, ValueError, csv.Error) as error:
        parser.error(str(error))
