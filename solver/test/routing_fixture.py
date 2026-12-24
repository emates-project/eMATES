"""Small two-route network shared by routing regression tests."""

import os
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


def run_case(exe, *, probabilities=(), sections=(), turns=(),
             vehicles=("1000,1,2,2-1,0",), duration_ms=180000, cache_probability=0):
    """Accept input rows as strings. Return non-EV trips, timed passages and log."""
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
            "14,600,0,0", "13,800,0,0", "21,200,200,0", "22,600,200,0",
            "2,1100,0,0",
        ))
        write("unsignalizedIntersection.txt", ("10", "11", "12", "13", "14", "21", "22"))
        write("vehicleFamily.txt", [
            f"{kind},4.4,1.83,1.315,1500,3,-5,1,0.5,0" for kind in ("2-0", "2-1")
        ])
        write("init.txt", ["NUM_THREAD=1"])
        write("fixedGenerateTable.txt", vehicles)
        write("vehicleRoutingProbability.txt", probabilities)
        write("trafficControlSection.txt", sections)
        write("trafficControlIntersection.txt", turns)
        write("trafficCounter.txt", [
            f"{i},{a},{b},50,30000" for i, (a, b) in enumerate(DIRECTIONS, 1)
        ])

        process = subprocess.run(
            [exe, "-d", tmp + "/", "-r", "1", "-c", "1", "-t", str(duration_ms),
             "-s", "-L", "--output-monitor-d", "--no-generate-random-vehicle",
             "--no-cache-routing-read", "--no-cache-routing-write",
             "--cache-routing-probability", str(cache_probability)],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=75,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        )
        if process.returncode:
            raise RuntimeError(f"solver exit {process.returncode}\n{process.stdout}")

        result = case / "result"
        trips = []
        for vehicle, kind, _, end, _, origin, goal, _ in rows(result / "vehicleTrip.txt"):
            end_ms = None if end == "******" else int(end)
            trips.append(Trip(vehicle, kind, end_ms, int(origin), int(goal)))

        passages = []
        for i, (a, b) in enumerate(DIRECTIONS, 1):
            for row in rows(result / "inst" / f"trcd{i:06d}.txt"):
                passages.append(Passage(int(row[0]), row[2], a, b))
        return trips, sorted(passages), process.stdout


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
