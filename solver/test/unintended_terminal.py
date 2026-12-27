"""Run with the injection driver, or with advmates-calc NaturalBranch."""

import csv
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest

from manual_samples import EXAMPLES
from routing_fixture import rows
from station_flow import prepare_station

summarize = runpy.run_path(str(EXAMPLES.parent / "doc/manual/analyze_trips.py"))["summarize"]


def prepare_branch(case, x):
    # At A each lane continues straight. At B only the right lane reaches
    # the requested terminal 4. Both lanes allow a straight exit to 3.
    (case / "intersection").mkdir()
    (case / "network.txt").write_text(
        "0,22,1\n1,2222,0,2\n2,221111,1,4,3\n3,11,2\n4,11,2\n")
    (case / "mapPosition.txt").write_text(
        f"0,-400,0,0\n1,0,0,0\n2,{x},0,0\n3,{x + 300},0,0\n4,{x},-300,0\n")
    (case / "intersection/000001.txt").write_text("0,103\n1,102\n100,3\n101,2\n")
    (case / "intersection/000002.txt").write_text(
        "0,201\n1,101\n1,201\n100,3\n100,201\n200,2\n200,3\n200,101\n")
    (case / "unsignalizedIntersection.txt").write_text("1\n2\n")


class DriverCase(unittest.TestCase):
    def run_vehicle(self, kind, *, mode=None, normal_cs=False, seed=1, spacing=None, gates=()):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            init = ("NUM_THREAD=1\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n"
                    f"RESULT_RUN_INFO_FILE={os.devnull}\n")
            env = dict(os.environ, OMP_NUM_THREADS="1")
            deviation = mode and mode.startswith("deviation")
            charging = mode in ("deviation_charge", "deviation_closed")
            origin, goal = (0, 4) if deviation or not mode else (1, 2)
            duration = 75000
            if mode:
                env["EMATES_TEST_INJECTION"] = mode
                duration = 300000 if charging else 120000 if deviation else 50000
            if charging:
                prepare_station(case, 1200, deadend=True)
                if mode == "deviation_closed":
                    (case / "trafficControlSection.txt").write_text("16,19,-,8-1\n")
            elif mode:
                source = EXAMPLES / ("Data3" if deviation else "Data1")
                shutil.copytree(source / "signals", case / "signals")
                for name in ("network.txt", "mapPosition.txt", "unsignalizedIntersection.txt"):
                    if (source / name).is_file():
                        shutil.copyfile(source / name, case / name)
            else:
                origin, goal = 0, 4
                prepare_branch(case, spacing)
                init += "THRESHOLD_VEHICLE_LANESHIFT=50\n"
            if deviation:
                init += "RECEIVE_WAITING_INFO_RATE=0\n"
            (case / "init.txt").write_text(init)
            (case / "inflowMonitor.txt").write_text(f"1,{origin}\n")
            request = (1000, origin, goal, kind, len(gates), *gates)
            (case / "fixedGenerateTable.txt").write_text(",".join(map(str, request)) + "\n")
            args = [EXE, "-d", tmp + "/", "-r", str(seed), "-c", "1",
                    "-t", str(duration),
                    "-s", "-L", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
            if kind == "8-1" or normal_cs:
                if not charging:
                    (case / "csList.txt").write_text("3,2,5\n" if normal_cs else "")
                (case / "vehicleFamily.txt").write_text(
                    "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n")
                args.append("--gen-ev")
            proc = subprocess.run(
                args, cwd=case, timeout=60, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, env=env)
            self.assertEqual(proc.returncode, 0, proc.stdout[-2400:])
            if mode:
                self.assertIn("TERMINAL_DRIVER_INJECTED " + mode, proc.stdout)
                self.assertIn("TERMINAL_DRIVER_BATCH_RESULT=0", proc.stdout)

            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as stream:
                summary, = csv.DictReader(stream)
            trip, = rows(result / "vehicleTrip.txt")
            entry, = rows(result / "inst/iflw000001.txt")
            self.assertEqual(entry[5], summary["vehicle_id"])
            self.assertLessEqual(int(entry[2]), int(entry[0]))
            self.assertEqual(entry[0], summary["start_ms"])
            self.assertEqual((trip[0], trip[1]), (summary["vehicle_id"], kind))
            self.assertEqual(len(trip), 19 if kind == "8-1" else 8)
            self.assertEqual(trip[3], summary["recorded_ms"])
            if charging:
                self.assertEqual(trip[16], "000019" if mode == "deviation_charge" else "")
            self.assertEqual(summary["vehicle_type"], kind)
            self.assertEqual(summary["requested_origin"], f"{origin:06d}")
            self.assertEqual(summary["requested_waypoints"], "|".join(f"{n:06d}" for n in gates))
            self.assertEqual(summary["requested_goal"], f"{goal:06d}")
            self.assertEqual(summary["final_goal"], f"{goal:06d}")
            for key in ("goal_changes", "search_failures", "prohibited_entries", "relaxed_choices"):
                self.assertEqual(summary[key], "0", summary)
            counts = summarize(result)
            self.assertEqual((counts["pre_entry"], counts["trips"]), (0, 1))
            self.assertEqual(counts["completed"] + counts["unintended_exit"], 1)
            self.assertEqual(counts["reached_goal"], counts["completed"])
            self.assertEqual(counts["completed"], int(summary["actual_exit"] == summary["final_goal"]))
            return summary


class TerminalTest(DriverCase):
    def test_normal_station(self):
        for kind in ("2-1", "8-1"):
            for mode, actual, status in (("early", "000002", "exited"),
                                         ("late", "000003", "unintended_exit")):
                with self.subTest(kind=kind, mode=mode):
                    summary = self.run_vehicle(kind, mode=mode, normal_cs=True)
                    self.assertEqual((summary["actual_exit"], summary["status"]), (actual, status))

    def test_early_recovery(self):
        for kind in ("2-1", "8-1"):
            with self.subTest(kind=kind):
                summary = self.run_vehicle(kind, mode="early")
                self.assertEqual(summary["actual_exit"], "000002")
                self.assertEqual(summary["status"], "exited")

    def test_committed_exit(self):
        for mode in ("late", "approach", "arrival"):
            for kind in ("2-1", "8-1"):
                with self.subTest(mode=mode, kind=kind):
                    summary = self.run_vehicle(kind, mode=mode)
                    self.assertEqual(summary["actual_exit"], "000003")
                    self.assertEqual(summary["status"], "unintended_exit")


class DeviationTest(DriverCase):
    def test_committed_section(self):
        for mode in ("deviation_control", "deviation", "deviation_loop", "deviation_gates"):
            gates = (1, 3) if mode == "deviation_gates" else ()
            for kind in ("2-1", "8-1"):
                with self.subTest(mode=mode, kind=kind):
                    summary = self.run_vehicle(kind, mode=mode, gates=gates)
                    self.assertEqual((summary["status"], summary["actual_exit"]), ("exited", "000004"))

    def test_charging_stop_feasibility(self):
        for mode in ("deviation_charge", "deviation_closed"):
            with self.subTest(mode=mode):
                summary = self.run_vehicle("8-1", mode=mode)
                self.assertEqual((summary["status"], summary["actual_exit"]), ("exited", "000004"))


class NaturalBranch(DriverCase):
    def test_turn(self):
        for spacing in (20, 30, 58):
            for seed in (1, 2):
                for kind in ("2-1", "8-1"):
                    with self.subTest(spacing=spacing, seed=seed, kind=kind):
                        row = self.run_vehicle(kind, seed=seed, spacing=spacing)
                        outcome = (row["actual_exit"], row["status"])
                        self.assertEqual(outcome, ("000004", "exited"), row)
                        print(spacing, seed, kind, *outcome)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    if len(sys.argv) == 1:
        sys.argv.append("TerminalTest")
    unittest.main()
