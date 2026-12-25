"""Verify that a low-SoC EV actually reaches its requested goal (#250)."""

import csv
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from cache_approach import count
from routing_fixture import rows, simulate


class ChargingFeasibilityTest(unittest.TestCase):
    def check_trip(self, *settings, goal_x=2600, on_route=False, weights=None,
                   charge=True, cache=False, saved=None, infeasible=False,
                   limits=(), station="19,2,60"):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)

            def write(name, *lines):
                (case / (name + ".txt")).write_text("\n".join(lines) + "\n")

            # Low SoC at 1, then either 2-3 or a 200 m detour via 2-21-19-22-3.
            # Removing 2-3 makes service and pass-through share the same road.
            junctions = (("2,1111,1,21", "3,1111,22,10") if on_route else
                         ("2,111111,1,3,21", "3,111111,2,10,22"))
            write("network", *junctions, "0,11,1", "1,1111,0,2", "21,1111,2,19",
                  "19,1111,21,22", "22,1111,19,3", "10,11,3")
            write("mapPosition", "0,0,0,0", "1,1700,0,0", "2,1800,0,0", "21,1800,100,0",
                  "19,1900,100,0", "22,2000,100,0", "3,2000,0,0", f"10,{goal_x},0,0")
            write("unsignalizedIntersection", "1", "2", "21", "19", "22", "3")
            write("init", "NUM_THREAD=1", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true", *settings)
            write("vehicleFamily", "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,0.4,2.2,0.3,0.01,0.9,8")
            write("fixedGenerateTable", "1000,0,10,8-1,0")
            write("csList", station)
            if limits:
                write("speedLimit", *limits)
            if weights:
                write("vehicleRoutingParam", weights)
            path = case / "cache" / "route.txt"
            if cache:
                path.parent.mkdir()
                write("vehicleRoutingPrefRank", "1,1")
                if saved is not None:
                    path.write_bytes(saved)
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-t", "250000", "-s", "-m", "-L",
                 "--gen-ev", "--no-generate-random-vehicle", "--cache-routing-probability", "1",
                 "--cache-routing-read" if saved is not None else "--no-cache-routing-read",
                 "--cache-routing-write" if cache else "--no-cache-routing-write"],
                env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 1 if infeasible else 0, proc.stdout[-2000:])
            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as stream:
                obs, = csv.DictReader(stream)
            for key in ("requested_goal", "final_goal"):
                self.assertEqual(obs[key], "000010", obs)
            self.assertEqual(obs["goal_changes"], "0")
            if infeasible:
                self.assertEqual(obs["status"], "routing_failed", obs)
                self.assertEqual(obs["actual_exit"], "")
                # Removing the station also changes the seeded initial SoC.
                first_failure = "000003000010" if station else "000002000003"
                self.assertRegex(proc.stdout, r"no feasible charging plan: vehicle=\d+ "
                                 r"reason=battery_infeasible remaining_j=[\d.e+-]+ section="
                                 + first_failure)
                if station:
                    self.assertRegex(proc.stdout, r"CS 000019 reason=battery_infeasible "
                                     r"remaining_j=[\d.e+-]+ section=000003000010")
                self.assertNotIn("entered CS Veh:", proc.stdout)
                return
            self.assertEqual(obs["status"], "exited", obs)
            self.assertEqual(obs["actual_exit"], obs["requested_goal"])
            trip, = rows(result / "vehicleTrip.txt")
            self.assertEqual(len(trip), 19)
            self.assertEqual(trip[0], obs["vehicle_id"])
            self.assertEqual(trip[3], obs["recorded_ms"])
            self.assertEqual(trip[16], "000019" if charge else "")
            self.assertEqual(int(trip[11]) > 0, charge)
            if weights == "0,0,0,0,0,0,0,0":
                scores = re.findall(r"search CS veh \d+ CS (\d+) cost (\S+)", proc.stdout)
                self.assertEqual(scores, [("000019", "0"), ("000010", "0")])
            if not charge:
                self.assertTrue(0 < float(trip[17]) < 0.02)
            if "RECEIVE_WAITING_INFO_RATE=1" in settings:
                choices = re.findall(rf"selected CS Veh: {trip[0]} CS: (\S+)", proc.stdout)
                self.assertGreater(len(choices), 1, proc.stdout[-2000:])
                self.assertEqual(set(choices), {"000019"})
            if cache:
                return path.read_bytes()

    def test_detour_and_reselection(self):
        for settings in ((), ("RECEIVE_WAITING_INFO_RATE=1",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=SUM_COST",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=COST",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=EUCLID",),
                         ("CS_SEARCH_STRATEGY_ORDINAL=RANDOM",)):
            with self.subTest(settings=settings):
                self.check_trip(*settings)

    def test_on_route_station(self):
        for service in (0, 1):
            with self.subTest(service=service):
                self.check_trip(on_route=True, weights=f"0,1,0,0,0,{service},0")

    def test_near_destination_and_reserve(self):
        self.check_trip(goal_x=2100, charge=False)
        self.check_trip("EV_ROUTING_RESERVE_SOC=0.02", goal_x=2100)
        self.check_trip("CS_SEARCH_STRATEGY_ORDINAL=EUCLID", goal_x=2100,
                        station="19,2,0", charge=False)
        # Both plans feasible and tied. Preserve the original order.
        self.check_trip(goal_x=2100, weights="0,0,0,0,0,0,0,0")

    def test_all_plans_infeasible(self):
        # Even an 80% departure from station 19 cannot cover the last 4 km.
        self.check_trip(goal_x=6000, infeasible=True)
        # No random draw and no unexamined direct fallback.
        self.check_trip("CS_SEARCH_STRATEGY_ORDINAL=RANDOM", station="", infeasible=True)
        # Service delays entry to the last section past 150 s. At 3 km/h
        # the auxiliaries alone require more than an 80% departure provides.
        self.check_trip(limits=("150000,300000,3,10,3",), infeasible=True)

    def test_power_basis_changes_onward_arrival(self):
        # A synthetic low efficiency moves only the AC-limited service into
        # the restrictive time window on the final section.
        limits = ("210000,400000,3,10,3",)
        self.check_trip(limits=limits, station="19,2,60,AUTO,0,0,BATTERY,0.12")
        self.check_trip(limits=limits, station="19,2,60,AUTO,0,0,AC,0.12", infeasible=True)

    def test_invalid_reserve(self):
        for value in ("-0.01", "1.01", "nan", "inf", "2%", "invalid", "", "0=2"):
            with self.subTest(value=value):
                result = simulate(EXE, init=(f"EV_ROUTING_RESERVE_SOC={value}",),
                                  duration_ms=1000, expected_exit=1)
                self.assertIn("ERROR: EV_ROUTING_RESERVE_SOC", result.log)

    def test_cached_direct_route_still_needs_charging(self):
        options = dict(cache=True, weights="1,0,0,0,0,0,0")
        cold = self.check_trip(**options)
        warm = self.check_trip(saved=cold, **options)
        self.assertEqual(count(cold, (1, 2, 3, 10)), 1)
        self.assertEqual(count(warm, (1, 2, 3, 10)), 2)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
