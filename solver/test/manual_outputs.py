"""Exercise the documented analysis CLI and check output names against the solver."""

import csv
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


SOLVER = Path(__file__).resolve().parents[1]
MANUAL = SOLVER.parent / "doc" / "manual"
HEADER = ("vehicle_id,vehicle_type,start_ms,recorded_ms,requested_origin,"
          "requested_waypoints,requested_goal,final_goal,actual_exit,status,"
          "search_failures,goal_changes,relaxed_choices,prohibited_entries").split(",")


def observation(vehicle, status, kind="8-1", goal="02"):
    return [vehicle, kind, "100", "1000", "01", "", "02", goal,
            goal if status == "exited" else "", status, "0", "0", "0", "0"]


class ManualTripAnalysis(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.directory = Path(folder.name) / "sample result"
        self.directory.mkdir()
        self.trips = [["01", "8-1", 100, 1000, 900, 200, 300, 700, 400, 900,
                       100, 400, 500, "01", "02", 70, "03", 0.55, 1]]
        self.obs = [observation("01", "exited")]

    def analyze(self, expected_code=0):
        for filename, rows in (("vehicleTrip.txt", self.trips),
                               ("routeObservations.csv", [HEADER] + self.obs)):
            with (self.directory / filename).open("w", newline="", encoding="utf-8") as out:
                csv.writer(out).writerows(rows)
        proc = subprocess.run(
            [sys.executable, "-B", str(MANUAL / "analyze_trips.py"), str(self.directory)],
            capture_output=True, text=True,
        )
        self.assertEqual(proc.returncode, expected_code, proc.stderr)
        if expected_code:
            self.assertEqual(proc.stdout, "")
            return proc.stderr
        return json.loads(proc.stdout)

    def test_mixed_vehicles_and_statuses(self):
        # Keep leading zeros, join out of order and separate changed goals from arrivals.
        self.trips.append(["1", "2-1", 100, 1000, 900, "01", "04", 12.5])
        changed = observation("1", "exited", "2-1", "04")
        changed[5], changed[11] = "05|06", "1"
        self.obs.append(changed)
        for status in ("unfinished", "interrupted", "routing_failed"):
            self.trips.append([status, "8-1", 100, "******", 900, "01", "02", 10])
            self.obs.append(observation(status, status))
        for vehicle, status in (("02", "stranded"), ("03", "exited")):
            self.trips.append([vehicle, "8-1", 100, 1000, 900, 0, 0, 0, 900, 900,
                               0, 0, 0, "01", "02", 10, "", 0, 0])
            self.obs.append(observation(vehicle, status))
        before = observation("04", "routing_failed")
        before[2] = ""
        self.obs.append(before)
        self.obs.reverse()
        self.assertEqual(self.analyze(), {
            "trips": 7, "completed": 3, "ev_completed": 2, "reached_goal": 2,
            "unfinished": 1, "interrupted": 1, "routing_failed": 1, "pre_entry": 1,
            "unintended_exit": 0, "stranded": 1, "charged": 1, "missing_cs_end": 0,
            "wait_ms": 100, "service_ms": 400,
        })

    def test_unintended_exit_current_and_legacy(self):
        # The EV ends at 03 instead of 02. The car exits at its initial goal
        # after its final goal changed to 04. Both have physical removal times.
        self.trips.append(["02", "2-1", 100, 1000, 900, "01", "04", 12.5])
        changed = observation("02", "exited", "2-1", "04")
        changed[8], changed[11] = "02", "1"
        self.obs.append(changed)
        self.obs[0][8] = "03"
        for status in ("unintended_exit", "exited"):
            with self.subTest(status=status):
                for row in self.obs:
                    row[9] = status
                counts = self.analyze()
                self.assertEqual(counts["trips"], 2)
                self.assertEqual(counts["unintended_exit"], 2)
                for key in ("completed", "reached_goal", "ev_completed", "charged",
                            "wait_ms", "service_ms"):
                    self.assertEqual(counts[key], 0, counts)

    def test_invalid_unintended_exit(self):
        self.obs[0][9] = "unintended_exit"
        for actual in ("", "02"):
            with self.subTest(actual=actual):
                self.obs[0][8] = actual
                self.assertIn("inconsistent exit/status", self.analyze(2))
        self.obs[0][8] = "03"
        self.trips[0][3] = "******"
        self.assertIn("vehicleTrip.txt:1", self.analyze(2))

    def test_depleted_ev_still_present_at_shutdown(self):
        self.trips = [["01", "8-1", 100, "******", 900, "01", "02", 12]]
        self.obs = [observation("01", "stranded")]
        counts = self.analyze()
        self.assertEqual(counts["stranded"], 1)
        self.assertEqual(counts["completed"] + counts["unfinished"], 0)
        self.trips[0][3] = 1000
        self.assertIn("******", self.analyze(2))

    def test_missing_end_is_excluded(self):
        self.trips[0][7] = 0
        result = self.analyze()
        self.assertEqual(result["missing_cs_end"], 1)
        for key in ("charged", "wait_ms", "service_ms"):
            self.assertEqual(result[key], 0)

    def test_earlier_service_must_fit_before_last_admission(self):
        self.trips[0][8] = 200
        self.trips[0][11:13] = [600, 700]
        self.assertIn("inconsistent CS times", self.analyze(2))

    def test_empty_run(self):
        self.trips.clear()
        self.obs.clear()
        self.assertEqual(sum(self.analyze().values()), 0)

    def test_malformed_trip(self):
        for field, value in ((3, "******"), (4, 901), (10, 101), (15, "NaN"),
                             (17, 1.1), (18, 2)):
            with self.subTest(column=field + 1):
                old = self.trips[0][field]
                self.trips[0][field] = value
                self.assertIn("vehicleTrip.txt:1", self.analyze(2))
                self.trips[0][field] = old
        self.trips[0].pop()
        self.assertIn("expected 8 or 19 fields", self.analyze(2))

    def test_inconsistent_join(self):
        self.obs.append(self.obs[0])
        self.assertIn("duplicate", self.analyze(2))
        self.obs.pop()
        self.trips.append(self.trips[0])
        self.assertIn("duplicate", self.analyze(2))
        self.trips.pop()
        self.obs[0][8] = ""
        self.assertIn("status", self.analyze(2))
        self.obs[0] = observation("01", "exited", goal="03")
        self.assertIn("mismatch", self.analyze(2))
        self.trips.clear()
        self.assertIn("missing trip", self.analyze(2))


class OutputReference(unittest.TestCase):
    def test_output_keys_and_defaults(self):
        text = (MANUAL / "outputs.md").read_text(encoding="utf-8")
        source = (SOLVER / "GVInitializer.cpp").read_text(encoding="utf-8")
        keys = re.findall(r'setNewString\(\s*"((?:RESULT|LOG|CACHE)_\w+)"', source)
        defaults = dict(re.findall(
            r'setNewString\(\s*"((?:RESULT|LOG|CACHE)_\w+)"\s*,\s*(?:\w+\s*\+\s*)?"([^"]+)"',
            source))
        self.assertEqual(set(keys) - set(defaults), {
            "RESULT_OUTPUT_DIRECTORY", "LOG_OUTPUT_DIRECTORY", "CACHE_INOUT_DIRECTORY",
        })
        for key in keys:
            with self.subTest(key=key):
                line = next((line for line in text.splitlines() if line.startswith("| `" + key + "` |")), "")
                self.assertIn("`" + key + "`", line)
                if key in defaults:
                    self.assertIn("`" + defaults[key] + "`", line)
        flags = re.findall(r'setNewFlag\(\s*"(FLAG_(?:OUTPUT|CACHE)_\w+)"\s*,\s*(true|false)', source)
        self.assertIn(("FLAG_OUTPUT_TRIP_INFO", "true"), flags)
        for flag, state in flags:
            self.assertIn("`{}={}`".format(flag, state), text)

    def test_observation_headers(self):
        text = (MANUAL / "outputs.md").read_text(encoding="utf-8")
        source = (SOLVER / "io" / "VehicleTripWriter.cpp").read_text(encoding="utf-8")
        headers = re.findall(r'<<\s*("vehicle_id,[^;]+?")\s*;', source)
        self.assertEqual(len(headers), 5)
        for parts in headers:
            header = "".join(re.findall(r'"([^"]+)"', parts))
            if header.endswith(r"\n"):
                header = header[:-2]
            else:
                self.assertTrue(header.startswith("vehicle_id,trip_start_ms,visit_index,"))
                extra = re.search(r'<<\s*(",planned_kwh,[^;]+?")\s*;', source)
                self.assertIsNotNone(extra)
                suffix = "".join(re.findall(r'"([^"]+)"', extra.group(1)))
                self.assertEqual(suffix.count(","), 8)
                self.assertIn(header + suffix, text.splitlines())
            self.assertIn(header, text.splitlines())


if __name__ == "__main__":
    unittest.main()
