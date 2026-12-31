"""Compare planned actions against real admissions and delivery on a short corridor."""

import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


LOG = re.compile(
    r"charging action (selected|committed) veh=(\d+) time_ms=(\d+) "
    r"kind=(\w+) station=(\S*) yen=(\S+)")


def run(exe, *, mode=True, fast=False, destination=False, tariff=None, seed=134,
        time_value=1, penalty=0, terminal=0, overlap=0, duration=360000, extra=(),
        failure=None, destination_power=500, external_power=60, first_leg=1,
        compete=False):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)

        def write(name, *lines):
            (root / (name + ".txt")).write_text("\n".join(lines) + "\n")

        # A fast station needs an ordinary downstream junction to allow onward travel.
        nodes = (0, 1, 2, 4, 3) if fast else (0, 1, 2, 3)
        write("network", "0,11,1", *(f"{b},1111,{a},{c}" for a, b, c
                                      in zip(nodes, nodes[1:], nodes[2:])), f"3,11,{nodes[-2]}")
        write("mapPosition", *(f"{node},{i * 200},0,0" for i, node in enumerate(nodes)))
        write("unsignalizedIntersection", *map(str, nodes[1:-1]))
        write("vehicleFamily", "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8")
        vehicles = ["1000,0,3,8-1,0"]
        if compete:
            vehicles.append("6000,0,3,8-1,0")
        write("fixedGenerateTable", *vehicles)
        write("vehicleRoutingParam", "0,1,0,0,0,1,0,1")
        stations = []
        if fast:
            stations.append("2,2,500,ALLOW,0,0")
        if destination:
            stations.append(f"3,1,{destination_power}" + (",AUTO,0,0,BATTERY,1,0" if compete else ""))
        write("csList", *stations)
        settings = ["NUM_THREAD=1", "RECEIVE_WAITING_INFO_RATE=0",
                    "FLAG_OUTPUT_EV_VISITS=true", f"RESULT_RUN_INFO_FILE={os.devnull}"]
        if compete:
            settings += ["EV_CHARGING_TRIGGER_SOC=0.8", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
                         "CS_SEARCH_STRATEGY_ORDINAL=COST"]
        if mode is not None:
            settings += [f"FLAG_COMPARE_CHARGING_ACTIONS={str(mode).lower()}",
                         f"EV_ACTION_YEN_PER_SECOND={time_value}",
                         f"EV_ACTION_TERMINAL_SOC={terminal}",
                         f"EV_ACTION_SHORTFALL_YEN_PER_KWH={penalty}",
                         f"EV_ACTION_ACTIVITY_SECONDS={overlap}"]
        if failure:
            settings.append("FLAG_USE_EV_EXTERNAL_CS=true")
            purpose = "OTHER" if failure == "missing_profile" else "DEFAULT"
            write("evExternalCS",
                  f"3,2,{purpose},0,900000,A,CLOSED,0,0,0,0,15,1000:60:1,1000:60:1")
        elif tariff is not None:
            settings.append("FLAG_USE_EV_EXTERNAL_CS=true")
            # Both continuations have the same total road demand and terminal target.
            prefix = f"3,{nodes[-2]},DEFAULT,0,900000,"
            write("evExternalCS",
                  prefix + f"A,OPEN,{external_power},{tariff},0,3600,15,1000:60:{first_leg},1000:60:1",
                  prefix + f"NONE,OPEN,0,0,0,0,15,2000:120:{first_leg+1},0:0:0")
        write("init", *settings, *extra)
        proc = subprocess.run(
            [str(exe), "-d", directory + "/", "-r", str(seed), "-t", str(duration),
             "-s", "-m", "-L", "--gen-ev", "--no-generate-random-vehicle",
             "--no-cache-routing-read", "--no-cache-routing-write"],
            cwd=root, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=60, text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if failure:
            return proc
        if proc.returncode:
            raise AssertionError(proc.stdout[-2500:])

        def read(name, reader):
            with (root / "result" / name).open(newline="") as stream:
                return list(reader(stream))

        trips = read("vehicleTrip.txt", csv.reader)
        visits = read("evVisits.csv", csv.DictReader)
        forecast = read("evExternalCS.csv", csv.DictReader) if tariff is not None else []
        if compete:
            return trips, visits, read("routeEvents.csv", csv.reader), proc.stdout
        trip, = trips
        return trip, visits, forecast, proc.stdout


class ChargingActionsTest(unittest.TestCase):
    def test_full_normal_destination(self):
        trips, visits, _, log = run(EXE, destination=True, seed=134, terminal=0.8,
                                    penalty=1000, compete=True)
        # Both EVs commit before either arrives. Only one can charge.
        self.assertEqual([row[1] for row in LOG.findall(log) if row[0] == "committed"
                          and row[3:5] == ("destination", "000003")], ["000000", "000001"])
        self.assertEqual({trip[0] for trip in trips}, {"000000", "000001"})
        self.assertEqual(sorted((v["vehicle_id"], v["cs_id"], v["state"]) for v in visits),
                         [("000000", "000003", "removed"), ("000001", "", "unvisited")])

    def test_default(self):
        for seed in (134, 1):
            with self.subTest(seed=seed):
                default = run(EXE, mode=None, destination=True, seed=seed)
                disabled = run(EXE, mode=False, destination=True, seed=seed,
                               terminal=0.8, penalty=100, overlap=600)
                self.assertEqual(default[:3], disabled[:3])
                self.assertNotIn("charging action ", default[-1])
                self.assertNotIn("charging action ", disabled[-1])
                self.assertEqual(default[0][16], "000003" if seed == 134 else "")

    def decision(self, kind, *, station="", **options):
        trip, visits, forecast, log = run(EXE, **options)
        events = LOG.findall(log)
        selected = [row[1:] for row in events if row[0] == "selected"]
        committed = [row[1:] for row in events if row[0] == "committed"]
        self.assertTrue(selected, log[-2500:])
        self.assertEqual(selected, committed)
        self.assertEqual({event[0] for event in committed}, {trip[0]})
        self.assertEqual({event[2] for event in committed}, {kind}, log[-2000:])
        if station:
            self.assertEqual({event[3] for event in committed}, {station})
        self.assertEqual(len(visits), 1)
        visit, = visits
        self.assertEqual(visit["vehicle_id"], trip[0])
        if trip[3] == "******":
            self.assertEqual(visit["state"], "unvisited")
            self.assertEqual(visit["charge_end_soc"], "")
        else:
            self.assertEqual(trip[13:15], ["000000", "000003"])
            if kind in ("local_fast", "destination"):
                self.assertEqual((trip[16], visit["cs_id"]), (station, station))
                self.assertLess(int(committed[-1][1]), int(visit["entry_ms"]))
                self.assertGreater(float(visit["charge_end_soc"]), float(visit["entry_soc"]))
                self.assertGreater(int(visit["service_ms"]), 0)
            else:
                self.assertEqual((visit["state"], trip[16]), ("unvisited", ""))
                self.assertEqual(trip[10:13], ["0", "0", "0"])
        return float(committed[0][4]), trip, forecast

    def test_destination_and_activity_overlap(self):
        common = dict(destination=True, terminal=0.8)
        self.decision("no_charge", **common)
        choice = dict(station="000003", penalty=100, **common)
        cost, trip, _ = self.decision("destination", **choice)
        discounted, same, _ = self.decision("destination", overlap=600, **choice)
        self.assertLess(discounted, cost)
        self.assertEqual(same, trip)  # Valuation does not shorten physical service.
        planned, partial, _ = self.decision("destination", duration=30000, **choice)
        self.assertEqual(planned, cost)
        self.assertEqual(partial[3], "******")  # Chosen and committed, no delivery yet.

    def test_local_fast(self):
        # The extra junction changes the random draw sequence. Seed 132 starts at 20%.
        common = dict(fast=True, seed=132, terminal=0.8)
        _, skipped, _ = self.decision("no_charge", **common)
        _, charged, _ = self.decision("local_fast", station="000002", penalty=100, **common)
        self.assertGreater(float(charged[17]), float(skipped[17]))

    def test_unpowered_destination(self):
        # Losing the destination port must not invalidate a feasible road journey.
        common = dict(destination=True, destination_power=0, penalty=100, terminal=0.8)
        self.decision("no_charge", **common)
        self.decision("external", station="A", tariff=10, time_value=0, **common)

    def test_local_vs_external(self):
        common = dict(fast=True, seed=132, external_power=500, penalty=100, terminal=0.3)
        self.decision("external", station="A", tariff=0, **common)
        self.decision("local_fast", station="000002", tariff=100, **common)
        # A 9 kWh reserve makes the first external leg infeasible without a local stop.
        self.decision("local_fast", station="000002", tariff=0,
                      extra=("EV_ROUTING_RESERVE_SOC=0.18",), **common)

    def test_local_purchase_to_reach_external_station(self):
        # The original 10 kWh covers the internal trip but not 8 kWh beyond
        # the exit plus a 2.5 kWh reserve. A higher departure target can cover it.
        common = dict(fast=True, seed=132, first_leg=8, tariff=0, penalty=100)
        reserve = ("EV_ROUTING_RESERVE_SOC=0.05",)
        _, _, control, _ = run(EXE, mode=False, extra=reserve, **common)
        self.assertEqual(control[0]["plan_reason"], "station_unreachable")
        _, visits, plans, log = run(EXE, extra=reserve + (
            "FLAG_SELECT_CS_QUANTITY=true", "CS_QUANTITY_TARGET_SOC=0.25"), **common)
        self.assertIn("kind=local_fast station=000002", log)
        self.assertAlmostEqual(float(visits[0]["charge_end_soc"]), .25)
        self.assertEqual(plans[0]["plan_reason"], "external_charge")

    def test_external_price_and_skip(self):
        common = dict(time_value=0, penalty=50, terminal=0.3)
        cheap, direct, plans = self.decision("external", station="A", tariff=10, **common)
        twice, _, _ = self.decision("external", station="A", tariff=20, **common)
        avoided, skipped, alternatives = self.decision("no_charge", tariff=100, **common)
        self.assertGreater(cheap, 0)
        self.assertAlmostEqual(twice, 2 * cheap, delta=0.01)
        self.assertGreater(avoided, twice)
        self.assertEqual(direct, skipped)
        for rows in (plans, alternatives):
            # Both options remain physically feasible. Forecast charging is not delivery.
            self.assertEqual([row["plan_reason"] for row in rows], ["external_charge", "no_charge"])
            self.assertGreater(float(rows[0]["forecast_charge_j"]), 0)
            self.assertEqual(float(rows[1]["forecast_charge_j"]), 0)

    def test_quantity_includes_external_shortfall(self):
        # Two local purchases are possible. Leaving with 23% is cheaper only if
        # we ignore the shortfall after driving 2 kWh to a 15 kWh terminal target.
        options = dict(fast=True, seed=132, time_value=0, tariff=100,
                       extra=("FLAG_SELECT_CS_QUANTITY=true", "CS_QUANTITY_PRICE_PER_KWH=10",
                              "CS_QUANTITY_FINAL_SOC=0.23", "CS_QUANTITY_TARGET_SOC=0.35",
                              "CS_QUANTITY_YEN_PER_SECOND=100"))
        self.decision("no_charge", penalty=0, **options)
        cost, _, _ = self.decision("local_fast", station="000002", penalty=50, **options)
        trip, visits, _, _ = run(EXE, penalty=50, **options)
        visit, = visits
        self.assertAlmostEqual(float(visit["charge_end_soc"]), .35, places=5)
        self.assertGreater(float(visit["accepted_kwh"]), 7)
        self.assertAlmostEqual(float(visit["payment_yen"]), 10 * float(visit["billed_kwh"]))
        self.assertAlmostEqual(cost, 10 * float(visit["planned_kwh"]), delta=0.01)

    def test_invalid_rates(self):
        for key, value in (("EV_ACTION_YEN_PER_SECOND", "-1"),
                           ("EV_ACTION_TERMINAL_SOC", "1.1"),
                           ("EV_ACTION_SHORTFALL_YEN_PER_KWH", "-1"),
                           ("EV_ACTION_ACTIVITY_SECONDS", "-1")):
            with self.subTest(key=key), self.assertRaisesRegex(AssertionError, key):
                run(EXE, mode=None, extra=("FLAG_COMPARE_CHARGING_ACTIONS=true", f"{key}={value}"))

    def test_no_continuation(self):
        for reason in ("no_continuation", "missing_profile"):
            with self.subTest(reason=reason):
                proc = run(EXE, failure=reason)
                self.assertIn(f"reason={reason}", proc.stdout)
                events = LOG.findall(proc.stdout)
                self.assertEqual([(e[0], e[3]) for e in events], [("selected", "failed")])
                self.assertNotIn("kind=no_charge", proc.stdout)

    def test_logit_repeats(self):
        # With both prices at JPY 50 per kWh these actions have the same cost.
        options = dict(time_value=0, penalty=50, tariff=50,
                       extra=("CS_SELECTION_RULE=TOP_K_LOGIT", "CS_LOGIT_K=1",
                              "CS_LOGIT_TEMPERATURE=100"))
        first = run(EXE, **options)
        second = run(EXE, **options)
        actions = LOG.findall(first[-1])
        self.assertTrue(actions)
        self.assertIn(actions[0][3], ("external", "no_charge"))
        self.assertEqual(actions, LOG.findall(second[-1]))
        self.assertEqual(first[:3], second[:3])


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
