"""Run with python3 solver/test/station_access.py build/solver/advmates-calc."""

import csv
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from routing_fixture import DETOUR, DIRECT, RoutingTestCase, rows, simulate
from station_flow import prepare_station


KINDS = ("2-1", "8-1")
STRICT = ("FLAG_STRICT_ROUTING=true", "RECEIVE_WAITING_INFO_RATE=0")
DISTANCE = ("1,0,0,0,0,0,0",)
TIME = ("0,1,0,0,0,0,0",)
EXTRA = "ALLOW,500,90"


def requests(goal, via="0"):
    return tuple(f"{t},1,{goal},{kind},{via}" for t, kind in zip((1000, 16000), KINDS))


class AccessCase(RoutingTestCase):
    def drive(self, policy, route, *, only_path=False, weights=DISTANCE, **options):
        station = "12,2,60" + ("," + policy if policy else "")
        closures = tuple(f"10,21,-,{kind}" for kind in KINDS) if only_path else ()
        result = simulate(
            EXE, stations=(station,), vehicles=requests(route[-1]), sections=closures,
            observe=True, init=STRICT, ev_capacity_kwh=50, routing_params=weights,
            duration_ms=200000, **options)
        self.assertEqual(result.events, [])
        self.assertNotIn("search CS veh", result.log)
        self.assertCountEqual([trip.kind for trip in result.trips], KINDS)
        for trip in result.trips:
            crossings = [p for p in result.passages if p.vehicle == trip.vehicle]
            self.assertSingleTrip(([trip], crossings, result.log), route, trip.kind)
        ev, = [line.split(",") for line in result.trip_bytes.decode().splitlines()
               if line and not line.startswith("#") and line.split(",")[1] == "8-1"]
        self.assertEqual(ev[16], "", "an unserved EV should have no charging visit")
        return result.cache

    def blocked(self, kind, *, via="0", only_path=False):
        result = simulate(
            EXE, stations=("12,2,60,FORBID",), vehicles=(f"1000,1,2,{kind},{via}",),
            sections=(f"10,21,-,{kind}",) if only_path else (),
            observe=True, init=STRICT, ev_capacity_kwh=50, routing_params=DISTANCE,
            duration_ms=5000, expected_exit=1)
        self.assertEqual(result.passages, [])
        self.assertEqual(result.trips, [])
        obs, = result.observations
        self.assertEqual(obs["status"], "routing_failed")
        self.assertEqual(obs["actual_exit"], "")
        self.assertEqual(obs["requested_waypoints"], "000012" if via != "0" else "")
        self.assertEqual([e["event"] for e in result.events], ["search_failed", "routing_stopped"])
        self.assertEqual(result.events[-1]["reason"], "no_route")


class StationAccessTest(AccessCase):
    def test_through_station(self):
        # The detour is about 166 m longer. Both vehicle types must actually
        # traverse the expected sections, even when the only route is costly.
        for policy in ("", "AUTO", "ALLOW", "ALLOW,0,0", EXTRA, "FORBID"):
            with self.subTest(policy=policy, network="two branches"):
                self.drive(policy, DETOUR if policy in (EXTRA, "FORBID") else DIRECT)
            with self.subTest(policy=policy, network="one branch"):
                if policy == "FORBID":
                    for kind in KINDS:
                        self.blocked(kind, only_path=True)
                else:
                    self.drive(policy, DIRECT, only_path=True)

    def test_weighted_seconds(self):
        self.drive("ALLOW,0,90", DIRECT)
        self.drive("ALLOW,0,90", DETOUR, weights=TIME)


class StationPolicyTest(AccessCase):
    def test_final_arrival_and_unserved_waypoint(self):
        self.drive("FORBID", DIRECT[:4])
        for kind in KINDS:
            with self.subTest(kind=kind):
                self.blocked(kind, via="1,12")

    def test_cache_policy_changes(self):
        # Store the same OD keys under different policies. A path valid on the
        # previous map may now be forbidden, or simply no longer optimal.
        options = dict(cache_probability=1, write_cache=True)
        free = self.drive("ALLOW,0,0", DIRECT, **options)
        self.assertIn(b"000010,000011,000012,000014,000013,000002", free)
        self.drive("FORBID", DETOUR, cache_input=free, **options)
        paid = self.drive(EXTRA, DETOUR, cache_input=free, **options)
        self.assertIn(b"000010,000021,000022,000013,000002", paid)
        self.drive("ALLOW,0,0", DIRECT, cache_input=paid, **options)

    def test_invalid_rows(self):
        for row in ("12,2,60,UNKNOWN", "12,2,60,ALLOW,5", "12,2,60,ALLOW,1,2,3",
                    "12,2,60,ALLOW,-1,0", "12,2,60,ALLOW,0,-1", "12,2,60,ALLOW,nan,0",
                    "12,2,60,ALLOW,0,inf", "12,2,60,ALLOW,0,5s", "12,2,60,FORBID,1,0",
                    "12,2,60,ALLOW,,10", "2,1,5,ALLOW", "12,2,60,",
                    "12,2,60,ALLOW,0,0,", "12,2,60,AUTO,0,0,DC,0.9",
                    "12,2,60,AUTO,0,0,AC,0", "12,2,60,AUTO,0,0,BATTERY,-0.1",
                    "12,2,60,AUTO,0,0,AC,1.01", "12,2,60,AUTO,0,0,BATTERY,nan",
                    "12,2,60,AUTO,0,0,AC,inf", "12,2,60,AUTO,0,0,AC,0.9x",
                    "12,2,60,AUTO,0,0,AC,", "12,2,60,FORBID,1,0,AC,1"):
            with self.subTest(row=row):
                result = simulate(EXE, stations=("# station policy", row),
                                  ev_capacity_kwh=50, duration_ms=1000, expected_exit=1)
                station = row.split(",")[0]
                self.assertRegex(result.log, rf"csList\.txt line 2 CS\[0*{station}\]")
        result = simulate(EXE, stations=("12,2,60,FORBID", "000012,2,60,ALLOW"),
                          ev_capacity_kwh=50, duration_ms=1000, expected_exit=1)
        self.assertIn("conflicting passage policies", result.log)

    def test_dead_end_policy(self):
        # Unlike station 12, station 19 here is adjacent to an OD endpoint.
        for policy in ("", ",AUTO", ",ALLOW", ",AUTO,10,0"):
            for kind in KINDS:
                with self.subTest(policy=policy, kind=kind):
                    self.dead_end(policy, kind)

    def dead_end(self, policy, kind):
        allowed = policy == ",ALLOW"
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 60, deadend=True)
            with (case / "init.txt").open("a") as stream:
                stream.write("FLAG_STRICT_ROUTING=true\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
            (case / "csList.txt").write_text(f"19,1,60{policy}\n")
            (case / "fixedGenerateTable.txt").write_text(f"1000,0,10,{kind},0\n")
            (case / "vehicleRoutingParam.txt").write_text(DISTANCE[0] + "\n")
            (case / "trafficCounter.txt").write_text("1,16,19,10,5000\n2,19,10,10,5000\n")
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-t", "150000", "-s", "-L",
                 "--output-monitor-d", "--gen-ev", "--no-generate-random-vehicle",
                 "--no-cache-routing-read", "--no-cache-routing-write"],
                cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=75,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 0 if allowed else 1, proc.stdout[-1800:])
            if policy == ",AUTO,10,0":
                self.assertRegex(proc.stdout, r"csList\.txt line 1 CS\[0*19\]")
                return
            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as stream:
                obs, = csv.DictReader(stream)
            self.assertEqual(obs["status"], "exited" if allowed else "routing_failed")
            self.assertEqual(obs["actual_exit"], "000010" if allowed else "")
            self.assertNotIn("search CS veh", proc.stdout)
            for i in (1, 2):
                path = result / "inst" / f"trcd{i:06d}.txt"
                hits = [r[2] for r in rows(path)] if path.exists() else []
                self.assertEqual(hits, [obs["vehicle_id"]] if allowed else [])


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
