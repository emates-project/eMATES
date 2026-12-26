"""Diagnose OD endpoints behind a fast station without changing passage rules."""
import csv
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from routing_fixture import rows
from station_flow import prepare_station


def requested_times(observations):
    """Only exits at the requested destination contribute to OD travel times."""
    return [int(row["recorded_ms"]) - int(row["start_ms"]) for row in observations
            if row["status"] == "exited" and row["actual_exit"] == row["requested_goal"]]


class IsolatedStationTest(unittest.TestCase):
    def simulate(self, fixed="", policy="", observe=True, strict=False, until=160000,
                 **inputs):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 60, deadend=True)
            with (case / "init.txt").open("a") as f:
                f.write(f"FLAG_OUTPUT_ROUTE_OBSERVATIONS={str(observe).lower()}\n"
                        f"FLAG_STRICT_ROUTING={str(strict).lower()}\n")
            (case / "csList.txt").write_text("\n\n19,2,60" + ("," + policy if policy else "") + "\n")
            (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
            (case / "fixedGenerateTable.txt").write_text("\n" + fixed)
            for key, data in inputs.items():
                (case / (key + ".txt")).write_text(data)
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "107", "-t", str(until), "-s", "-m", "-L",
                 "--gen-ev", "--no-generate-random-vehicle", "--no-cache-routing-read",
                 "--no-cache-routing-write"],
                env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, int(strict), proc.stdout[-2000:])
            result = case / "result"
            trip = result / "vehicleTrip.txt"
            trips = list(rows(trip)) if trip.exists() else []
            observations, events = [], []
            for name, target in (("routeObservations", observations), ("routeEvents", events)):
                path = result / (name + ".csv")
                self.assertEqual(path.exists(), observe)
                if observe:
                    with path.open(newline="") as stream:
                        target.extend(csv.DictReader(stream))
            return proc.stdout, trips, observations, events

    def test_passage_and_substitutions(self):
        for kind in ("2-1", "8-1"):
            for origin, goal, substitute, count in ((0, 10, 4, 1), (10, 0, 19, 2)):
                for policy in ("", "FORBID", "ALLOW"):
                    with self.subTest(kind=kind, origin=origin, policy=policy):
                        log, trips, obs, events = self.simulate(
                            f"1000,{origin},{goal},{kind},0\n", policy)
                        row, = obs
                        trip, = trips
                        allowed = policy == "ALLOW"
                        final = goal if allowed else substitute
                        self.assertEqual(row["vehicle_type"], kind)
                        self.assertEqual(int(row["requested_origin"]), origin)
                        self.assertEqual(int(row["requested_goal"]), goal)
                        self.assertEqual(int(row["final_goal"]), final)
                        self.assertEqual(row["status"], "exited", row)
                        self.assertEqual(int(row["actual_exit"]), final)
                        self.assertEqual(trip[0], row["vehicle_id"])
                        self.assertEqual(trip[3], row["recorded_ms"])
                        self.assertEqual(int(trip[14 if kind == "8-1" else 6]), final)
                        self.assertEqual(int(row["goal_changes"]), 0 if allowed else count)
                        self.assertEqual(row["prohibited_entries"], "0")
                        changes = [event for event in events if event["event"] == "goal_changed"]
                        self.assertEqual(len(changes), int(row["goal_changes"]))
                        if allowed:
                            self.assertNotIn("blocks non-charging passage", log)
                            self.assertNotIn("replacement_goal=", log)
                            self.assertEqual(requested_times(obs), [int(trip[3]) - int(trip[2])])
                            continue
                        self.assertIn(f"csList.txt line 3 CS[000019] policy={policy or 'AUTO'}", log)
                        self.assertEqual(requested_times(obs), [])
                        self.assertEqual(changes[0]["from"], row["requested_goal"])
                        self.assertEqual(changes[-1]["to"], row["final_goal"])
                        for change in changes:
                            self.assertIn(f"requested_origin={origin:06} requested_goal={goal:06} "
                                          f"previous_goal={change['from']} replacement_goal={change['to']} "
                                          "reason=no_route", log)

    def test_without_observations(self):
        for origin, goal, direction in ((0, 10, "inbound"), (10, 0, "outbound")):
            with self.subTest(origin=origin):
                log, _, _, _ = self.simulate(
                    f"1000,{origin},{goal},2-1,0\n21000,{origin},{goal},2-1,0\n",
                    observe=False, until=30000)
                self.assertIn("fixedGenerateTable.txt:2:", log)
                self.assertEqual(log.count("blocks non-charging passage"), 1)
                self.assertIn(f"endpoint=000010 direction={direction}", log)
                self.assertIn(f"requested_origin={origin:06} requested_goal={goal:06}", log)
                self.assertIn("reason=no_route total=2", log)
                self.assertEqual(log.count("WARNING: set new goal:"), 1 if goal == 10 else 2)

    def test_strict(self):
        for observe in (False, True):
            log, trips, obs, events = self.simulate(
                "1000,0,10,2-1,0\n", strict=True, observe=observe)
            self.assertIn("direction=inbound", log)
            self.assertIn("strict routing stopped:", log)
            self.assertIn("goal=000010 reason=no_route", log)
            self.assertNotIn("replacement_goal=", log)
            self.assertEqual(trips, [])
            if observe:
                row, = obs
                self.assertEqual(row["status"], "routing_failed")
                self.assertEqual(row["requested_goal"], "000010")
                self.assertEqual(row["final_goal"], "000010")
                self.assertEqual(row["actual_exit"], "")
                self.assertEqual(row["goal_changes"], "0")
                self.assertEqual(requested_times(obs), [])
                self.assertFalse(any(event["event"] == "goal_changed" for event in events))

    def test_setup_only(self):
        log, _, _, _ = self.simulate(
            "1000,0,4,2-1,0\n2000,10,19,2-1,0\n", observe=False, until=100,
            generateTable="0,50000,0,10,0,2-1,0\n")
        self.assertNotIn("blocks non-charging passage", log)
        log, _, _, _ = self.simulate(
            policy="AUTO", observe=False, until=100,
            odGroup="OD,7,1\n10,0\nD,2,1\n10\n",
            groupedGenerateTable="5000,60000,P,7,P,7,1800,2-1,0\n"
                                 "5000,60000,N,0,G,2,1800,2-1,0\n")
        self.assertEqual(log.count("blocks non-charging passage"), 2)
        for line, direction in enumerate(("outbound", "inbound"), 1):
            self.assertRegex(log, rf"groupedGenerateTable.txt:{line}: .*direction={direction}")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
