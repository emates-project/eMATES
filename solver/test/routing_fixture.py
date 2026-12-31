"""Shared routing regression networks and output helpers."""

import csv
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from typing import NamedTuple, Optional


# The two branches between 10 and 13 are collapsed into higher-rank links.
DIRECT = (1, 10, 11, 12, 14, 13, 2)
DETOUR = (1, 10, 21, 22, 13, 2)
SECTIONS = {(a, b) for path in (DIRECT, DETOUR) for a, b in zip(path, path[1:])}
DIRECTIONS = sorted(SECTIONS | {(b, a) for a, b in SECTIONS})


class Trip(NamedTuple):
    vehicle: str
    kind: str
    end_ms: Optional[int]
    origin: int
    recorded_goal: int


class Passage(NamedTuple):
    time_ms: int
    vehicle: str
    start: int
    end: int


def rows(path):
    for line in path.read_text().splitlines():
        if line and not line.startswith("#"):
            yield line.split(",")


def data3_fast_stations(case):
    """Insert two fast stations on Data3 near OD nodes 10 and 9."""
    source = Path(__file__).resolve().parents[2] / "examples" / "Data3"
    shutil.copytree(source / "signals", case / "signals")

    def write(filename, lines):
        (case / (filename + ".txt")).write_text("\n".join(lines) + "\n")

    def extend(filename, replacements, more):
        lines = (source / (filename + ".txt")).read_text().splitlines()
        write(filename, [replacements.get(int(line.split(",")[0]), line)
                         for line in lines if line.strip()] + more)

    extend("network", {10: "10,21,19", 9: "9,21,20", 16: "16,212121,19,18,3",
                       15: "15,212121,20,3,17"}, ["19,1111,16,10", "20,1111,15,9"])
    extend("mapPosition", {10: "10,100,-300,0", 9: "9,100,300,0"},
           ["19,100,-200,0", "20,100,200,0"])
    write("unsignalizedIntersection",
          [(source / "unsignalizedIntersection.txt").read_text(), "19", "20"])
    write("csList", ["19,2,60", "20,2,60"])
    write("vehicleRoutingParam", ["1,0,0,0,0,0,0"])


class Simulation(NamedTuple):
    trips: list
    passages: list
    log: str
    trip_bytes: Optional[bytes]
    observations: Optional[list]
    events: Optional[list]
    cache: Optional[bytes]
    auxiliary: Optional[list]
    cs_intervals: Optional[list]


def run_case(exe, **options):
    """Return the three original outputs for route-only assertions."""
    result = simulate(exe, **options)
    return result.trips, result.passages, result.log


def simulate(exe, *, probabilities=(), sections=(), turns=(),
             vehicles=("1000,1,2,2-1,0",), duration_ms=180000, cache_probability=0,
             observe=False, trip_output=True, ev_capacity_kwh=None, auxiliary=(), battery=(),
             drivetrain=(), init=(),
             cache_input=None, write_cache=False, expected_exit=0, threads=1,
             loops=1, injection="", stations=(), routing_params=(), preferred_ranks=(),
             branch=("21,200,200,0", "22,600,200,0"), counter_positions=None,
             monitor=True, external=()):
    """Accept input rows as strings and keep legacy and optional outputs separate."""
    exe = Path(exe).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)

        def write(name, lines):
            if lines:
                (case / name).write_text("\n".join(lines) + "\n")

        write("network.txt", (
            "1,11,10", "10,111111,1,11,21", "11,1111,10,12", "12,1111,11,14",
            "14,1111,12,13", "13,111111,14,2,22", "21,1111,10,22",
            "22,1111,21,13", "2,11,13",
        ))
        write("mapPosition.txt", (
            "1,-300,0,0", "10,0,0,0", "11,200,0,0", "12,400,0,0",
            "14,600,0,0", "13,800,0,0", *branch,
            "2,1100,0,0",
        ))
        write("unsignalizedIntersection.txt", ("10", "11", "12", "13", "14", "21", "22"))
        families = [
            f"{kind},4.4,1.83,1.315,1500,3,-5,1,0.5,0" for kind in ("2-0", "2-1")
        ]
        # These cases read trip, event and detector files only. Avoid rewriting
        # the progress file on every step in the temporary network.
        settings = [f"NUM_THREAD={threads}", f"RESULT_RUN_INFO_FILE={os.devnull}"]
        if observe:
            settings.append("FLAG_OUTPUT_ROUTE_OBSERVATIONS=true")
        if stations:
            settings.append("FLAG_GEN_CS=true")
            write("csList.txt", stations)
        if ev_capacity_kwh is not None:
            settings.append("FLAG_GEN_EV=true")
            families.append("8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,"
                            f"{ev_capacity_kwh},2.2,0.29,0.01,0.9,8")
        write("vehicleFamily.txt", families)
        write("evAuxiliary.txt", auxiliary)
        write("evBattery.txt", battery)
        write("evExternalCS.txt", external)
        write("evDrivetrain.txt", drivetrain)
        write("init.txt", [*settings, *init])
        write("fixedGenerateTable.txt", vehicles)
        write("vehicleRoutingProbability.txt", probabilities)
        write("trafficControlSection.txt", sections)
        write("trafficControlIntersection.txt", turns)
        cache_path = case / "cache" / "route.txt"
        if cache_input is not None or write_cache:
            # Only static routes are exported. Keep weights and rank fixed
            # so separate solver processes generate the same key.
            cache_path.parent.mkdir(exist_ok=True)
            routing_params = routing_params or ("1,0,0,0,0,0,0",)
            preferred_ranks = preferred_ranks or ("1,1",)
            if cache_input is not None:
                cache_path.write_bytes(cache_input)
        write("vehicleRoutingParam.txt", routing_params)
        write("vehicleRoutingPrefRank.txt", preferred_ranks)
        positions = counter_positions or {}
        directions = DIRECTIONS if monitor else ()
        write("trafficCounter.txt", [
            f"{i},{a},{b},{positions.get((a, b), 50)},30000"
            for i, (a, b) in enumerate(directions, 1)
        ])

        process = subprocess.run(
            [exe, "-d", tmp + "/", "-r", "1", "-c", str(threads), "-t", str(duration_ms),
             "--num-loops", str(loops),
             "-s", "-L" if trip_output else "-l", "--output-monitor-d" if monitor else "-m",
             "--no-generate-random-vehicle",
             "--cache-routing-read" if cache_input is not None else "--no-cache-routing-read",
             "--cache-routing-write" if write_cache else "--no-cache-routing-write",
             "--cache-routing-probability", str(cache_probability)],
            env=dict(os.environ, OMP_NUM_THREADS=str(threads),
                     EMATES_TEST_INJECTION=injection), cwd=case, timeout=75,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        )
        if process.returncode != expected_exit:
            raise RuntimeError(f"solver exit {process.returncode}\n{process.stdout}")
        if expected_exit and loops > 1 and (case / "result2").exists():
            raise AssertionError("batch continued after failure")

        result = case / "result"
        trips = []
        trip_file = result / "vehicleTrip.txt"
        trip_bytes = trip_file.read_bytes() if trip_file.exists() else None
        if trip_output and (not expected_exit or trip_file.exists()):
            for row in rows(trip_file):
                # Completed EVs have 19 fields. All unfinished trips have eight.
                if len(row) not in (8, 19):
                    raise ValueError(f"Unexpected trip format: {row}")
                origin, goal = row[13:15] if len(row) == 19 else row[5:7]
                end_ms = None if row[3] == "******" else int(row[3])
                trips.append(Trip(row[0], row[1], end_ms, int(origin), int(goal)))

        passages = []
        for i, (a, b) in enumerate(directions, 1):
            detector = result / "inst" / f"trcd{i:06d}.txt"
            if expected_exit and not detector.exists():
                continue  # A failed first step may precede detector output.
            for row in rows(detector):
                passages.append(Passage(int(row[0]), row[2], a, b))
        def read_csv(name):
            path = result / name
            if path.exists():
                with path.open(newline="") as stream:
                    return list(csv.DictReader(stream))
            return None

        return Simulation(trips, sorted(passages), process.stdout, trip_bytes,
                          read_csv("routeObservations.csv"), read_csv("routeEvents.csv"),
                          cache_path.read_bytes() if write_cache and
                          (not expected_exit or cache_path.exists()) else None,
                          read_csv("evAuxiliary.csv"), read_csv("csInterval.csv"))


class RoutingTestCase(unittest.TestCase):
    def assertSingleTrip(self, result, route, kind="2-1"):
        """Check a completed trip without rerouting failures or a goal change."""
        trips, passages, log = result
        self.assertEqual(len(trips), 1)
        trip = trips[0]
        self.assertEqual(trip.kind, kind)
        self.assertEqual((trip.origin, trip.recorded_goal), (route[0], route[-1]))
        self.assertIsNotNone(trip.end_ms)
        self.assertNotRegex(
            log, r"search route\(from:.*failed|set new goal:|violates traffic regulation"
        )
        # Check every directed section, including the approach to the goal.
        self.assertEqual(
            [(p.vehicle, p.start, p.end) for p in passages],
            [(trip.vehicle, a, b) for a, b in zip(route, route[1:])],
        )
        self.assertLessEqual(passages[-1].time_ms, trip.end_ms)
