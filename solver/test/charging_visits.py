"""Station visits across one trip, including censored and destination charging."""

import csv
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from routing_fixture import data3_fast_stations


ROOT = Path(__file__).resolve().parents[2]
ANALYZER = ROOT / "doc" / "manual" / "analyze_trips.py"


def simulate(case, scenario, *, power=10, end=None, record=True, trips=True, alias=False,
             energy=False, target=None, intervals=False, options=()):
    """Keep the short, deliberately tiny battery fixtures independent of route choice."""
    case.mkdir()

    def write(name, *rows):
        (case / (name + ".txt")).write_text("\n".join(rows) + "\n")

    settings = ["NUM_THREAD=1", "RECEIVE_WAITING_INFO_RATE=0",
                "CS_SEARCH_STRATEGY_ORDINAL=COST", "FLAG_OUTPUT_RUN_INFO=false"]
    if trips:
        settings.append("FLAG_OUTPUT_ROUTE_OBSERVATIONS=true")
    if intervals:
        settings.append("FLAG_OUTPUT_CS_INTERVAL=true")
    if alias:
        aliased_key = ("RESULT_CS_INTERVAL_FILE" if intervals else
                       "RESULT_EV_LINK_ENERGY_FILE" if energy else "RESULT_EV_VISITS_FILE")
        settings.append(f"{aliased_key}=./network.txt")
    if record:
        settings.append("FLAG_OUTPUT_EV_VISITS=true")
    if energy:
        settings.append("FLAG_OUTPUT_EV_LINK_ENERGY=true")
    if scenario in ("normal", "none", "signal", "turns"):
        source = ROOT / "examples" / "Data1"
        for name in ("network.txt", "mapPosition.txt"):
            shutil.copyfile(source / name, case / name)
        shutil.copytree(source / "signals", case / "signals")
        write("vehicleFamily", "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8")
        if scenario == "turns":
            write("fixedGenerateTable", "1000,1,3,8-1,0", "6000,1,2,8-1,0")
        else:
            write("fixedGenerateTable", "1000,2,4,8-1,0" if scenario == "signal" else "1000,1,3,8-1,0")
        write("csList", "3,200,500" if scenario == "normal" else "3,1,0")
        seed, duration = 131, 260000
    else:
        nodes = [0, 1, 19, 20, 10]
        positions = [0, 1950, 2050, 4450, 4550]
        stations = [f"19,2,{power}"]
        capacity, seed, duration = 0.45, 1, 700000
        if scenario == "quantity":
            positions = [0, 200, 400, 600, 800]
            stations = ["19,2,500,ALLOW,0,0"]
            capacity, seed, duration = 50, 132, 90000
            settings += ["FLAG_SELECT_CS_QUANTITY=true", f"CS_QUANTITY_TARGET_SOC={target}",
                         "FLAG_COMPARE_CHARGING_ACTIONS=true", "EV_ACTION_TERMINAL_SOC=0.21",
                         "EV_ACTION_SHORTFALL_YEN_PER_KWH=1000"]
            # Forecast at 60 km/h consumes more than the accelerating approach.
            write("evDrivetrain", "8-1,DRIVE,0,0,0,0.9,synthetic",
                  "8-1,DRIVE,59,0,0,0.9,synthetic", "8-1,DRIVE,60,0,0,0.05,synthetic")
        elif scenario == "two":
            nodes[-1:] = [21, 22, 10]
            positions += [4650, 4750]
            settings.append("CS_SEARCH_STRATEGY_RECV_INFO=COST")
            stations.append("21,2,15")
        elif scenario == "mixed":
            stations.append("10,1,15")
        write("network", "0,11,1",
              *(f"{b},1111,{a},{c}" for a, b, c in zip(nodes, nodes[1:], nodes[2:])),
              f"10,11,{nodes[-2]}")
        write("mapPosition", *(f"{n},{x},0,0" for n, x in zip(nodes, positions)))
        write("unsignalizedIntersection", *map(str, nodes[1:-1]))
        write("vehicleFamily", "2-1,4.4,1.83,1.315,0,3,-5,1,0.5,0",
              f"8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,{capacity},2.2,0.3,0.01,0.9,8")
        write("fixedGenerateTable", "1000,0,10,8-1,0")
        write("vehicleRoutingParam", "1,0,0,0,0,0,0")
        write("csList", *stations)
    write("init", *settings)
    run = subprocess.run(
        [EXE, "-d", str(case) + "/", "-r", str(seed), "-t", str(end or duration),
         "-s", "-m", "-L" if trips else "-l", "--gen-ev", "--no-generate-random-vehicle",
         "--no-cache-routing-read", "--no-cache-routing-write", *options],
        cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=150,
        text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if alias:
        if run.returncode != 1 or f"{aliased_key} requires a distinct file" not in run.stdout:
            raise AssertionError(run.stdout[-2000:])
        return
    if run.returncode:
        raise RuntimeError(run.stdout[-2000:])
    if scenario == "quantity" and not any(
            "charging action committed" in line and "kind=local_fast station=000019" in line
            for line in run.stdout.splitlines()):
        raise AssertionError(run.stdout[-2000:])
    return case / "result"


class VisitTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def external_trip(self, name, seed, profiles=None, purpose="DEFAULT"):
        """Data3 with two fast stations and a designated outbound OD."""
        case = self.root / name
        case.mkdir()
        data3_fast_stations(case)

        def write(filename, rows):
            (case / (filename + ".txt")).write_text("\n".join(rows) + "\n")

        write("vehicleFamily", ["8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8"])
        write("fixedGenerateTable", ["1000,0,4,8-1,0"])
        settings = ["NUM_THREAD=1", "RECEIVE_WAITING_INFO_RATE=0", "FLAG_EV_COMM=false",
                    "FLAG_VERBOSE=false", f"RESULT_RUN_INFO_FILE={os.devnull}"]
        if profiles:
            settings += ["FLAG_USE_EV_EXTERNAL_CS=true", f"EV_EXTERNAL_CS_PURPOSE={purpose}"]
        write("evExternalCS", profiles or ["ignored while disabled"])
        write("init", settings)
        run = subprocess.run([EXE, "-d", str(case) + "/", "-r", str(seed), "-t", "150000",
                              "-s", "-m", "-L", "--gen-ev", "--no-generate-random-vehicle",
                              "--no-cache-routing-read", "--no-cache-routing-write"],
                             cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=60,
                             text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.assertEqual(run.returncode, 0, run.stdout[-1500:])
        with (case / "result" / "vehicleTrip.txt").open() as stream:
            trip, = csv.reader(stream)
        output = case / "result" / "evExternalCS.csv"
        if not profiles:
            self.assertFalse(output.exists())
            return trip, []
        with output.open() as stream:
            rows = list(csv.DictReader(stream))
        self.assertTrue(all(None not in row and None not in row.values() for row in rows))
        return trip, rows

    def test_external_exit(self):
        common = "4,3,DEFAULT,0,200000,"
        rows = [common + "A,CLOSED,0,0,0,0,12,10000:600:7,2000:100:1",
                common + "B,OPEN,60,0,60,1800,12,10000:600:7,2000:100:1",
                common + "C,DENIED,60,30,0,1800,12,10000:600:7,2000:100:1",
                common + "NONE,OPEN,0,0,0,0,12,12000:700:8,0:0:0"]
        for seed, expected in ((105, 0.196510), (1, 0.746510)):
            baseline, _ = self.external_trip(f"base{seed}", seed)
            self.assertEqual((baseline[3], baseline[16]), ("102100", ""))
            self.assertAlmostEqual(float(baseline[17]), expected, places=5)
            trip, (closed, free, denied, skip) = self.external_trip(f"enabled{seed}", seed, rows)
            self.assertEqual(trip, baseline)
            self.assertEqual((closed["plan_reason"], denied["plan_reason"]), ("closed", "access_denied"))
            self.assertEqual(free["actual_exit_ms"], trip[3])
            self.assertAlmostEqual(float(free["actual_exit_soc"]), expected, places=5)
            self.assertEqual((skip["plan_reason"], skip["station_id"]), ("no_charge", ""))
            if seed == 105:
                self.assertEqual(free["plan_reason"], "external_charge")
                self.assertEqual(float(free["forecast_cost_yen"]), 0)
                self.assertGreater(float(free["forecast_charge_j"]), 0)
                self.assertAlmostEqual(float(free["forecast_final_j"]), 12 * 3600000)
                self.assertGreater(float(skip["forecast_shortfall_j"]), 0)
            else:
                self.assertEqual(free["plan_reason"], "no_charge_needed")
        _, (closed,) = self.external_trip("closed", 105, rows[:1])
        self.assertEqual(closed["options_reason"], "no_continuation")
        _, (missing,) = self.external_trip("missing", 105, rows, purpose="OTHER")
        self.assertEqual(missing["options_reason"], "missing_profile")

    def run_trip(self, scenario, **settings):
        case = self.root / (scenario + str(settings.get("power", "")))
        folder = simulate(case, scenario, **settings)
        with (folder / "vehicleTrip.txt").open() as stream:
            trip, = csv.reader(stream)
        with (folder / "evVisits.csv").open() as stream:
            visits = list(csv.DictReader(stream))
        if scenario in ("none", "signal"):
            snapshot, = visits
            self.assertEqual((snapshot["state"], snapshot["visit_index"]), ("unvisited", "0"))
            self.assertEqual((snapshot["entry_soc"], snapshot["charge_end_soc"]), ("", ""))
            self.assertAlmostEqual(float(snapshot["recorded_soc"]), float(trip[17]), places=5)
            visits = []
        for i, row in enumerate(visits, 1):
            self.assertEqual((row["vehicle_id"], row["trip_start_ms"], row["visit_index"]),
                             (trip[0], trip[2], str(i)))
            self.assertEqual(int(row["recorded_ms"]), int(trip[2]) + int(trip[4]))
            self.assertTrue(0 <= float(row["entry_soc"]) < 0.8)
            if row["charge_end_ms"]:
                self.assertAlmostEqual(float(row["charge_end_soc"]), 0.8)
            if len(trip) == 19:
                self.assertAlmostEqual(float(row["recorded_soc"]), float(trip[17]), places=5)
        if len(trip) == 19:
            self.assertEqual(int(trip[8]) + int(trip[12]), int(trip[4]))
            self.assertEqual(trip[9], trip[4])
            for col, name in enumerate(("wait_ms", "service_ms", "dwell_ms"), 10):
                self.assertEqual(sum(int(v[name]) for v in visits), int(trip[col]))
            if visits:
                self.assertEqual(trip[16], visits[-1]["cs_id"])
                self.assertEqual(trip[5:8], [visits[-1][k] for k in
                                              ("entry_ms", "charge_start_ms", "charge_end_ms")])
        return folder, trip, visits

    def analyze(self, folder, charged, service):
        run = subprocess.run([sys.executable, "-B", ANALYZER, folder],
                             capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        counts = json.loads(run.stdout)
        self.assertEqual((counts["charged"], counts["service_ms"], counts["missing_cs_end"]),
                         (charged, service, 0))

    def test_two_fast_stations(self):
        # The target cap introduced in #257 prevents overshoot at station 19.
        # The second visit therefore needs 678 steps, one more than before #257.
        for power, first, total in ((10, 111400, 179200), (5, 222600, 290400)):
            with self.subTest(power=power):
                folder, trip, visits = self.run_trip("two", power=power)
                self.assertEqual([v["cs_id"] for v in visits], ["000019", "000021"])
                self.assertEqual([int(v["dwell_ms"]) for v in visits], [first, 67800])
                self.assertEqual(int(trip[12]), total)
                self.assertEqual(int(trip[8]), 289700)
                self.assertEqual(int(trip[4]), 289700 + total)
                self.assertNotEqual(visits[0]["entry_soc"], visits[1]["entry_soc"])
                self.assertLess(float(visits[-1]["recorded_soc"]), 0.8)
                for v, kw in zip(visits, (power, 15)):
                    self.assertEqual(v["state"], "restarted")
                    self.assertEqual(v["restart_ms"], v["charge_end_ms"])
                    self.assertEqual(v["removal_ms"], "")
                    # Admission includes one sleep step. Check that the saved SOC
                    # accounts for the last driving step before delivery begins.
                    delta = float(v["charge_end_soc"]) - float(v["entry_soc"])
                    steps = math.ceil(delta * 0.45 * 3600000 / (kw * 100))
                    self.assertEqual(int(v["service_ms"]), (steps + 1) * 100)
                self.analyze(folder, 1, total)

    def test_normal_and_mixed(self):
        normal, trip, (visit,) = self.run_trip("normal")
        self.assertEqual(trip[5:9], ["23900", "23900", "240800", "22900"])
        self.assertEqual(trip[10:13], ["0", "216900", "217000"])
        self.assertEqual(visit["removal_ms"], "240900")
        self.assertEqual(visit["restart_ms"], "")
        self.analyze(normal, 1, 216900)
        fast, trip, (visit,) = self.run_trip("fast")
        self.assertEqual(trip[8], "277900")
        self.assertEqual(visit["service_ms"], "119500")
        self.analyze(fast, 1, 119500)
        mixed, trip, (first, last) = self.run_trip("mixed")
        self.assertEqual((first["cs_id"], last["cs_id"]), ("000019", "000010"))
        self.assertEqual(first["dwell_ms"], "119500")
        self.assertEqual(last["state"], "removed")
        self.assertEqual((last["charge_end_ms"], last["removal_ms"], last["restart_ms"]),
                         ("466100", "466200", ""))
        self.assertEqual((last["service_ms"], last["dwell_ms"]), ("67800", "67900"))
        self.assertEqual((trip[8], trip[12]), ("277800", "187400"))
        self.analyze(mixed, 1, 187300)

        # Two different vehicles, sharing only their type and insertion time.
        combined = self.root / "combined"
        combined.mkdir()
        for name in ("vehicleTrip.txt", "routeObservations.csv"):
            other = (mixed / name).read_text().splitlines()[-1]
            (combined / name).write_text((fast / name).read_text()
                                         + other.replace("000000,", "000001,", 1) + "\n")
        self.analyze(combined, 2, 306800)

    def test_second_visit_cutoff(self):
        _, trip, (first, last) = self.run_trip("mixed", end=399300)
        self.assertEqual((len(trip), trip[3]), (8, "******"))
        self.assertEqual((first["restart_ms"], first["dwell_ms"]), ("248500", "119500"))
        self.assertEqual((last["state"], last["service_ms"]), ("charging", "1000"))
        self.assertLess(float(last["entry_soc"]), float(last["recorded_soc"]))
        self.assertLess(float(last["recorded_soc"]), 0.8)
        self.assertEqual(first["recorded_soc"], last["recorded_soc"])
        for key in ("charge_end_ms", "restart_ms", "removal_ms", "charge_end_soc"):
            self.assertEqual(last[key], "")

    def test_straight_and_right(self):
        folder = simulate(self.root / "turns", "turns", energy=True, record=False, trips=False)
        with (folder / "evLinkEnergy.csv").open() as stream:
            approach = [r for r in csv.DictReader(stream) if r["from_id"] == "000001"]
        self.assertEqual(len(approach), 3)
        self.assertEqual({r["to_id"]: int(r["count"]) for r in approach},
                         {"": 2, "000002": 1, "000003": 1})

    def test_link_energy(self):
        for scenario, start, wh, sections, turns in (
                ("signal", 0.2, 50000, 2, 1),
                ("normal", 0.2, 50000, 2, 1),
                ("two", 0.8, 450, 6, 3)):
            with self.subTest(scenario=scenario):
                folder, trip, visits = self.run_trip(scenario, energy=True)
                with (folder / "evLinkEnergy.csv").open() as stream:
                    rows = list(csv.DictReader(stream))
                self.assertEqual(sum(not r["to_id"] for r in rows), sections)
                self.assertEqual(sum(bool(r["to_id"]) for r in rows), turns)
                self.assertTrue(all(r["vehicle_type"] == "8-1" and r["count"] == "1" for r in rows))
                stations = {v["cs_id"] for v in visits}
                self.assertFalse(any(r["via_id"] in stations and r["to_id"] for r in rows))
                supplied = sum(float(v["charge_end_soc"]) - float(v["entry_soc"]) for v in visits)
                self.assertAlmostEqual(sum(float(r["net_wh"]) for r in rows),
                                       (start + supplied - float(trip[17])) * wh, delta=0.05)
                if scenario == "signal":
                    self.assertGreater(int(trip[4]), 70000)
                    self.assertGreater(sum(float(r["auxiliary_wh"]) for r in rows), 35)

    def test_quantity_at_boundary(self):
        # The arrival step takes SOC just below 0.1974, but still above 0.196.
        for target, admitted in ((0.196, False), (0.1974, True)):
            with self.subTest(target=target):
                folder = simulate(self.root / str(target), "quantity", energy=True, target=target)
                with (folder / "vehicleTrip.txt").open() as stream:
                    trip, = csv.reader(stream)
                with (folder / "evVisits.csv").open() as stream:
                    visit, = csv.DictReader(stream)
                with (folder / "evLinkEnergy.csv").open() as stream:
                    legs = list(csv.DictReader(stream))
                self.assertNotEqual(trip[3], "******")
                self.assertEqual(trip[16], "000019" if admitted else "")
                if admitted:
                    self.assertEqual(visit["state"], "restarted")
                    self.assertLess(float(visit["entry_soc"]), target)
                    self.assertAlmostEqual(float(visit["charge_end_soc"]), target)
                    supplied = target - float(visit["entry_soc"])
                else:
                    self.assertEqual(visit["state"], "unvisited")
                    self.assertEqual(trip[10:13], ["0", "0", "0"])
                    supplied = 0
                # Immediate departure must not merge the approach into the next leg.
                self.assertCountEqual([(r["from_id"], r["via_id"]) for r in legs if not r["to_id"]],
                                      [("000000", "000001"), ("000001", "000019"),
                                       ("000019", "000020"), ("000020", "000010")])
                self.assertTrue(all(r["count"] == "1" for r in legs))
                self.assertFalse(any(r["via_id"] == "000019" and r["to_id"] for r in legs))
                self.assertAlmostEqual(sum(float(r["net_wh"]) for r in legs),
                                       (0.2 + supplied - float(trip[17])) * 50000, delta=0.05)

    def test_no_visit(self):
        folder, trip, visits = self.run_trip("none")
        self.assertFalse((folder / "evLinkEnergy.csv").exists())
        self.assertEqual(trip[5:8] + trip[10:13], ["0"] * 6)
        self.assertEqual(trip[8], trip[4])
        self.assertEqual(visits, [])
        self.analyze(folder, 0, 0)

    def test_station_intervals(self):
        on, off = "--output-cs-interval", "--no-output-cs-interval"
        baseline = simulate(self.root / "default", "normal")
        disabled = simulate(self.root / "disabled", "normal", intervals=True, options=(on, off))
        enabled = simulate(self.root / "enabled", "normal", options=(off, on, "-s", "-m"))
        for folder in (baseline, disabled):
            self.assertFalse((folder / "csInterval.csv").exists())
            for name in ("vehicleTrip.txt", "evVisits.csv", "routeObservations.csv"):
                self.assertEqual((folder / name).read_bytes(), (enabled / name).read_bytes())
        with (enabled / "csInterval.csv").open() as stream:
            rows = list(csv.DictReader(stream))
        self.assertTrue(all(None not in r and None not in r.values() for r in rows))
        self.assertEqual({r["cs_id"] for r in rows}, {"000003"})
        self.assertEqual({r["report_status"] for r in rows}, {"not_applicable"})
        self.assertEqual({r["estimated_wait_s"] for r in rows}, {""})
        self.assertEqual([int(r["end_ms"]) for r in rows if r["charging"] == "1"],
                         list(range(23900, 240800, 100)))
        self.assertEqual(rows[2407]["charging"], "0")
        self.assertGreater(float(rows[2407]["battery_energy_kwh"]), 0)
        self.assertEqual(float(rows[2408]["battery_energy_kwh"]), 0)
        with (enabled / "evVisits.csv").open() as stream:
            visit, = csv.DictReader(stream)
        self.assertAlmostEqual(sum(float(r["battery_energy_kwh"]) for r in rows),
                               50 * (float(visit["charge_end_soc"]) - float(visit["entry_soc"])))
        simulate(self.root / "alias", "normal", intervals=True, alias=True)

    def test_output_switches(self):
        collision = self.root / "collision"
        simulate(collision, "normal", alias=True)
        self.assertEqual((collision / "network.txt").read_bytes(),
                         (ROOT / "examples" / "Data1" / "network.txt").read_bytes())
        simulate(self.root / "energy_alias", "normal", alias=True, energy=True)
        folder = simulate(self.root / "off", "normal", record=False, end=30000, energy=True)
        self.assertFalse((folder / "evVisits.csv").exists())
        with (folder / "evLinkEnergy.csv").open() as stream:
            legs = list(csv.DictReader(stream))
        self.assertEqual(len(legs), 3)
        self.assertTrue(all((r["closed"], r["end_ms"]) == ("0", "30100") for r in legs))
        folder = simulate(self.root / "on", "normal", trips=False, end=30000)
        self.assertFalse((folder / "vehicleTrip.txt").exists())
        self.assertFalse((folder / "routeObservations.csv").exists())
        with (folder / "evVisits.csv").open() as stream:
            visit, = csv.DictReader(stream)
        self.assertEqual(visit["state"], "charging")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
