"""Check the first CS decision on Data3. Pass station-flow-driver as argument 1."""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from collections import namedtuple
from pathlib import Path

from station_flow import prepare_station


Score = namedtuple("Score", "total route charge yen wait seconds wait_cost road penalty passes")
SCORE = re.compile(
    r"search CS veh \d+ CS (\d+) cost (\S+) \(Route (\S+) ChgTime (\S+) Yen (\S+) "
    r"Wait ([^)]+)\) ChargeSeconds (\S+) WaitCost (\S+) Road (\S+) PassCost (\S+) PassCount (\d+)")


class StationBoundariesTest(unittest.TestCase):
    def first_choice(self, strategy, goal, normal=False, *, policy="FORBID",
                     pass_cost=0, time_weight=0):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 60, deadend=goal == 4)
            # Hold initial SoC at 20% across OD pairs. Allow a decision even
            # when the driver has already nominated the terminal station.
            (case / "init.txt").write_text(
                "NUM_THREAD=1\nRECEIVE_WAITING_INFO_RATE=1\n"
                f"CS_SEARCH_STRATEGY_RECV_INFO={strategy}\n")
            stations = "4,2,5\n" if normal else ""
            (case / "csList.txt").write_text(stations + f"19,1,60,{policy}\n")
            (case / "fixedGenerateTable.txt").write_text(f"1000,0,{goal},8-1,0\n")
            (case / "vehicleRoutingParam.txt").write_text(f"1,{time_weight},0,0,0,0.5,0,3\n")
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "107", "-t", "100000", "-s", "-m", "-L",
                 "--no-generate-random-vehicle", "--gen-ev",
                 "--no-cache-routing-read", "--no-cache-routing-write"],
                cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(proc.returncode, 0, proc.stdout[-2000:])
            choice = re.search(r"selected CS Veh: \d+ CS: (\d+) Cost: (\S+)", proc.stdout)
            self.assertIsNotNone(choice, proc.stdout[-2000:])
            rows = SCORE.findall(proc.stdout[:choice.start()])
            self.assertCountEqual([int(row[0]) for row in rows], {19, goal}, proc.stdout[-2000:])
            scores = {int(node): Score(*map(float, values)) for node, *values in rows}

        for node, score in scores.items():
            # Only the no-service route to 10 passes through 19. Reaching
            # 19 to charge, even mid-trip, never counts as a pass.
            passes = int(node == 10)
            self.assertEqual((score.passes, score.penalty), (passes, pass_cost * passes))
            self.assertTrue(0 < score.road < 2000, score)
            self.assertEqual((score.yen, score.wait, score.wait_cost), (0, 0, 0))
            # 50 kWh, 20% to 80%, plus the small energy use before the decision.
            power = 60 if node == 19 else 5 if normal else 0
            if power:
                self.assertAlmostEqual(score.seconds, 30 * 3600 / power, delta=600 / power)
            else:
                self.assertEqual((score.seconds, score.charge), (0, 0))
            route = score.road + pass_cost * passes
            service = 0.5 * score.seconds
            # The solver prints six significant digits.
            self.assertAlmostEqual(score.route, route, delta=0.06)
            self.assertAlmostEqual(score.charge, service, delta=0.08)
            self.assertAlmostEqual(score.total, route + service, delta=0.11)
        selected = scores[int(choice[1])].total
        self.assertEqual(selected, min(s.total for s in scores.values()))
        self.assertEqual(float(choice[2]), selected)
        return scores

    def test_station_boundaries(self):
        for strategy in ("COST", "SUM_COST", "WAITING_SUM_COST"):
            with self.subTest(strategy=strategy):
                direct = self.first_choice(strategy, 4)
                normal = self.first_choice(strategy, 4, normal=True)
                through = self.first_choice(strategy, 10, policy="ALLOW,500,90", pass_cost=500)
                terminal = self.first_choice(strategy, 19)
                self.assertEqual(direct[4].road, normal[4].road)
                self.assertEqual(direct[19], normal[19])
                if strategy == "COST":
                    self.assertEqual(through[19].road, terminal[19].road)
                    self.assertLess(through[19].road, through[10].road)
                else:
                    self.assertEqual(through[19].road, through[10].road)
                    self.assertGreater(direct[19].road, terminal[19].road)

    def test_weighted_access_cost_only_for_passage(self):
        # The same physical path reaches 10 with or without service at 19.
        # The pass still counts at zero cost. A paid pass reverses the choice.
        free = self.first_choice("SUM_COST", 10, policy="ALLOW,0,0", time_weight=2)
        paid = self.first_choice("SUM_COST", 10, policy="ALLOW,1200,90",
                                 time_weight=2, pass_cost=1200 + 2 * 90)
        self.assertEqual(free[19], paid[19])
        self.assertEqual(free[10].road, paid[10].road)
        self.assertLess(free[10].total, free[19].total)
        self.assertGreater(paid[10].total, paid[19].total)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
