"""Run with python3 solver/test/terminal_section.py build/solver/advmates-calc."""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from cache_approach import count
from station_flow import prepare_station


class TerminalSectionTest(unittest.TestCase):
    def test_direct_and_tied_station_detours(self):
        # #218. Two symmetric dead-end stations and an ordinary destination.
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 60, deadend=True)
            for name, changes in (
                ("network", {9: "9,21,20", 15: "15,212121,20,3,17", 20: "20,1111,15,9"}),
                ("mapPosition", {9: "9,100,300,0", 20: "20,100,200,0"}),
            ):
                path = case / (name + ".txt")
                rows = {int(r.split(",")[0]): r for r in path.read_text().splitlines()}
                rows.update(changes)
                path.write_text("\n".join(rows.values()) + "\n")
            with (case / "unsignalizedIntersection.txt").open("a") as stream:
                stream.write("20\n")
            (case / "init.txt").write_text(
                "NUM_THREAD=1\nRECEIVE_WAITING_INFO_RATE=0\nFLAG_EV_COMM=false\nFLAG_VERBOSE=false\n")
            (case / "csList.txt").write_text("19,2,60\n20,2,60\n")
            (case / "fixedGenerateTable.txt").write_text("1000,0,4,8-1,0\n")
            (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
            # Bracket the first decision's entry offset independently of the
            # route cost. The first two detectors fire on entry, the third later.
            (case / "trafficCounter.txt").write_text(
                "1,1,2,0.01,10000\n2,1,2,0.772,10000\n3,1,2,0.774,10000\n")
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "105", "-t", "150000", "-s", "-L",
                 "--output-monitor-d", "--no-output-monitor-s",
                 "--no-generate-random-vehicle", "--gen-ev", "--no-cache-routing-read",
                 "--no-cache-routing-write"], cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"),
                timeout=60, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 0, proc.stdout[-1200:])
            first, selected = proc.stdout.split("selected CS Veh:", 1)
            self.assertRegex(selected, r"^ \d+ CS: 000004\b")
            roads = {int(n): float(c) for n, c in re.findall(
                r"search CS veh \d+ CS (\d+) .*? Road (\S+) PassCost 0\b", first)}
            self.assertEqual(set(roads), {4, 19, 20})
            times = []
            for sensor in (1, 2, 3):
                path = case / "result" / "inst" / f"trcd{sensor:06d}.txt"
                stamp, = [int(s.split(",")[0]) for s in path.read_text().splitlines()
                          if s and not s.startswith("#")]
                times.append(stamp)
            self.assertEqual(times[0], times[1], times)
            self.assertLess(times[1], times[2], times)
            self.assertAlmostEqual(roads[4], 339.750 - 0.773, delta=0.001)
            for station in (19, 20):
                self.assertAlmostEqual(roads[station] - roads[4], 388.748, delta=0.002)

    def first_choice(self, x, *, origin=0, time_only=False, cache=False, saved=None,
                     rejected=False):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 60, deadend=True)
            # Only the endpoint of 3 -> 4 moves. The prefix to 19 via 16
            # does not change, even though a visit to 19 ends with a trip to 4.
            positions = case / "mapPosition.txt"
            lines = positions.read_text().splitlines()
            positions.write_text("".join(
                (f"4,{x},0,0" if int(line.split(",")[0]) == 4 else line) + "\n"
                for line in lines))
            (case / "csList.txt").write_text("4,2,5\n19,2,60\n")
            (case / "fixedGenerateTable.txt").write_text(f"1000,{origin},4,8-1,0\n")
            (case / "vehicleRoutingPrefRank.txt").write_text("1,1\n")
            (case / "vehicleRoutingParam.txt").write_text(
                "0,1,0,0,0,0,0\n" if time_only else "1,0,0,0,0,0,0\n")
            path = case / "cache" / "route.txt"
            if cache:
                path.parent.mkdir()
                if saved is not None:
                    path.write_bytes(saved)
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "107", "-t", "100000", "-s", "-m", "-L",
                 "--no-generate-random-vehicle", "--gen-ev",
                 "--cache-routing-probability", "1" if cache else "0",
                 "--cache-routing-read" if saved is not None else "--no-cache-routing-read",
                 "--cache-routing-write" if cache else "--no-cache-routing-write"],
                cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 0, proc.stdout[-2000:])
            self.assertEqual("route cache is invalid" in proc.stdout, rejected, proc.stdout[-2000:])

            decision = re.search(r"selected CS Veh: (\d+) CS: (\d+|nullpt)", proc.stdout)
            self.assertIsNotNone(decision, proc.stdout[-2000:])
            first = proc.stdout[:decision.start()]
            scores = re.findall(
                rf"search CS veh {decision[1]} CS (\d+) cost (\S+) \(Route (\S+)", first)
            self.assertCountEqual([int(node) for node, _, _ in scores], [4, 19], first[-1500:])
            costs = {}
            for node, total, route in scores:
                value = float(route)
                self.assertTrue(0 < value < 1e10, scores)  # exclude VehicleEV::MAX_COST
                self.assertEqual(value, float(total), scores)  # no charging terms weighted
                costs[int(node)] = value
            # The winner may change when the destination moves.
            self.assertNotEqual(decision[2], "nullpt", scores)
            selected = int(decision[2])
            self.assertEqual(costs[selected], min(costs.values()), scores)
            return (costs, selected), path.read_bytes() if cache else None

    def test_distance_and_cache_reload(self):
        results = []
        for x in (250, 600):
            baseline, _ = self.first_choice(x)
            cold, exported = self.first_choice(x, cache=True)
            warm, rewritten = self.first_choice(x, cache=True, saved=exported)
            # The initial OD route uses the cache. CS trials evaluate their
            # own prefixes, independent of the stored OD route.
            od_path = (1, 2, 3, 4)
            self.assertEqual(count(rewritten, od_path), count(exported, od_path) + 1)
            self.assertEqual(cold, baseline)
            self.assertEqual(warm, baseline)
            results.append(baseline[0])
        short, long = results
        self.assertAlmostEqual(long[4] - short[4], 350, delta=0.01)
        self.assertEqual(long[19], short[19])

    def test_legacy_cache_headers(self):
        baseline, current = self.first_choice(250, cache=True)
        header, rows = current.split(b"\n", 1)
        for old in (header.replace(b"|movements:1", b""), header.split(b"|cs:", 1)[0]):
            with self.subTest(header=old):
                self.assertNotEqual(old, header)
                legacy = old + b"\n" + rows
                choice, rewritten = self.first_choice(250, cache=True, saved=legacy, rejected=True)
                self.assertEqual(choice, baseline)
                self.assertEqual(rewritten, current)

    def test_adjacent_destination(self):
        # From 9, the first choice is made on 15 -> 3, one section from 4.
        for time_only in (False, True):
            with self.subTest(time_only=time_only):
                (short, _), _ = self.first_choice(250, origin=9, time_only=time_only)
                (long, _), _ = self.first_choice(600, origin=9, time_only=time_only)
                if time_only:
                    self.assertGreater(long[4], short[4])
                else:
                    self.assertAlmostEqual(long[4] - short[4], 350, delta=0.01)
                self.assertEqual(long[19], short[19])


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
