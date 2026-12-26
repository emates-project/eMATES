"""Verify actual exits and detector crossings at a fast station on a through road."""
import csv
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from routing_fixture import rows
from station_flow import prepare_station


FORWARD = ((16, 19, -10), (19, 20, 10), (20, 10, 10))
REVERSE = ((20, 19, -10), (19, 16, 10), (16, 3, 10))


class StationPassageTest(unittest.TestCase):
    def check_trip(self, kind, start, goal, station=True, banned=False, unavailable=False):
        detectors = REVERSE if start == 10 else FORWARD
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 600 if station else None)
            if unavailable:
                (case / "csList.txt").write_text("19,0,60,ALLOW\n")
            with (case / "init.txt").open("a") as stream:
                stream.write("FLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
                if banned:
                    stream.write("FLAG_STRICT_ROUTING=true\n")
            if banned:
                # The only way to node 10 goes through this movement.
                (case / "trafficControlIntersection.txt").write_text(f"16,19,20,-,{kind}\n")
            (case / "fixedGenerateTable.txt").write_text(f"1000,{start},{goal},{kind},0\n")
            (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
            (case / "trafficCounter.txt").write_text("".join(
                f"{i},{a},{b},{offset},5000\n"
                for i, (a, b, offset) in enumerate(detectors, 1)))
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "107", "-t", "150000", "-s", "-L",
                 "--output-monitor-d", "--gen-ev", "--no-generate-random-vehicle",
                 "--no-cache-routing-read", "--no-cache-routing-write"],
                env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 1 if banned else 0, proc.stdout[-2000:])
            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as stream:
                obs, = csv.DictReader(stream)
            self.assertEqual(obs["vehicle_type"], kind)
            self.assertEqual(int(obs["requested_origin"]), start)
            self.assertEqual(int(obs["requested_goal"]), goal)
            self.assertEqual(obs["final_goal"], obs["requested_goal"])
            for field in ("goal_changes", "relaxed_choices", "prohibited_entries"):
                self.assertEqual(obs[field], "0", obs)

            trip_file = result / "vehicleTrip.txt"
            trips = list(rows(trip_file)) if trip_file.exists() else []
            crossings = []
            for i in range(1, 4):
                path = result / "inst" / f"trcd{i:06d}.txt"
                # Initial route failure can precede detector file creation.
                crossings.append([] if banned and not path.exists() else list(rows(path)))
            if banned:
                self.assertEqual(obs["status"], "routing_failed")
                self.assertEqual(obs["actual_exit"], "")
                self.assertEqual(obs["search_failures"], "1")
                self.assertIn("reason=no_route", proc.stdout)
                self.assertEqual(trips, [])
                self.assertEqual(crossings, [[], [], []])
                return

            self.assertEqual(obs["status"], "exited", obs)
            self.assertEqual(obs["actual_exit"], obs["requested_goal"])
            self.assertEqual(obs["search_failures"], "0")
            trip, = trips
            self.assertEqual(trip[:2], [obs["vehicle_id"], kind])
            self.assertEqual(trip[3], obs["recorded_ms"])
            if kind == "8-1":
                self.assertEqual(len(trip), 19)
                self.assertEqual(trip[16], "", "unexpected charging visit")
                self.assertEqual(trip[5:8], ["0", "0", "0"])
                self.assertEqual(list(map(int, trip[13:15])), [start, goal])
            else:
                self.assertEqual(len(trip), 8)
                self.assertEqual(list(map(int, trip[5:7])), [start, goal])

            expected = 1 if goal == 19 else 3
            self.assertEqual([len(samples) for samples in crossings],
                             [1] * expected + [0] * (3 - expected))
            samples = [group[0] for group in crossings[:expected]]
            self.assertTrue(all(row[2] == trip[0] for row in samples))
            times = [int(row[0]) for row in samples]
            self.assertEqual(times, sorted(times))
            self.assertLessEqual(times[-1], int(trip[3]))

    def test_through_both_directions(self):
        for kind in ("2-1", "8-1"):
            for start, goal in ((0, 10), (10, 0)):
                for station in (False, True):
                    with self.subTest(kind=kind, start=start, station=station):
                        self.check_trip(kind, start, goal, station)

    def test_pass_unavailable_station(self):
        self.check_trip("8-1", 0, 10, unavailable=True)

    def test_station_as_destination(self):
        for kind in ("2-1", "8-1"):
            for start in (0, 10):
                with self.subTest(kind=kind, start=start):
                    self.check_trip(kind, start, 19)

    def test_banned_without_detour(self):
        for kind in ("2-1", "8-1"):
            with self.subTest(kind=kind):
                self.check_trip(kind, 0, 10, banned=True)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
