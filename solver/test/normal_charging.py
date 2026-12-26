"""Run with python3 solver/test/normal_charging.py build/solver/advmates-calc."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"


def run_case(places, power_kw, strategy="COST", time_weight=0, *, settings=""):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        for name in ("network.txt", "mapPosition.txt"):
            shutil.copy(DATA / name, case)
        shutil.copytree(DATA / "signals", case / "signals")
        (case / "init.txt").write_text(
            "NUM_THREAD=1\nRECEIVE_WAITING_INFO_RATE=0\n"
            f"CS_SEARCH_STRATEGY_ORDINAL={strategy}\n"
        )
        (case / "csList.txt").write_text(f"3,{places},{power_kw}{settings}\n")
        # Allow for traction on the approach, even with regeneration disabled.
        (case / "vehicleFamily.txt").write_text(
            "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,1,2.2,0.3,0.01,0.9,8\n"
        )
        (case / "fixedGenerateTable.txt").write_text("1000,1,3,8-1,0\n")
        (case / "vehicleRoutingParam.txt").write_text(f"1,0,0,0,0,{time_weight},0\n")
        result = subprocess.run(
            [EXE, "-d", tmp + "/", "-r", "131", "-t", "600000" if places and power_kw else "60000", "-s", "-m", "-L",
             "--no-generate-random-vehicle", "--gen-ev",
             "--no-cache-routing-read", "--no-cache-routing-write"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60,
        )
        if result.returncode:
            raise RuntimeError(result.stdout)
        trip, = (case / "result" / "vehicleTrip.txt").read_text().splitlines()
        return trip.split(","), result.stdout


class NormalChargingTest(unittest.TestCase):
    def test_capacity_independent_completion(self):
        durations = []
        forecasts = []
        # Each station delivers 5 kW to the battery, including the AC-rated port.
        for places, kw, settings in ((1, 5, ""), (100, 5, ""), (200, 5, ""),
                                     (1, 6.25, ",AUTO,0,0,AC,0.8"),
                                     (1, 5, ",AUTO,0,0,BATTERY,0.8")):
            with self.subTest(places=places, settings=settings):
                row, log = run_case(places, kw, time_weight=1, settings=settings)
                self.assertEqual(len(row), 19, log)
                self.assertEqual(row[13:15], ["000001", "000003"], row)
                self.assertEqual(row[16], "000003")
                self.assertGreaterEqual(float(row[17]), 0.8)
                # Seed 131 starts at 20%. Service from 20% to 80% at 5 kW
                # takes 432 s, plus energy used before the decision.
                charge_time, = re.findall(r"ChgTime (\S+)", log)
                forecasts.append(float(charge_time))
                self.assertGreaterEqual(float(charge_time), 432)
                self.assertLess(float(charge_time), 576)
                # Includes entry and exit processing. Check battery increments
                # separately in charging-test.
                durations.append(int(row[3]) - int(row[5]))
        self.assertEqual(len(set(durations)), 1)
        self.assertEqual(len(set(forecasts)), 1)
        self.assertGreaterEqual(durations[0], 432000)

    def test_stopped_station(self):
        for places, power in ((2, 0), (0, 5)):
            for strategy in ("COST", "SUM_COST", "WAITING_SUM_COST", "EUCLID", "RANDOM"):
                with self.subTest(places=places, strategy=strategy):
                    row, log = run_case(places, power, strategy)
                    self.assertEqual(len(row), 19, log)
                    self.assertEqual(row[13:15], ["000001", "000003"], row)
                    self.assertGreater(int(row[3]), 1000)
                    self.assertEqual(row[5:8], ["0", "0", "0"])
                    self.assertEqual(row[10:12], ["0", "0"])
                    self.assertEqual(row[16], "")
                    self.assertLess(float(row[17]), 0.8)
                    self.assertIn("csList.txt line 1 CS[000003]: charging unavailable "
                                  f"(capacity={places}, rated power={power} kW)", log)
                    self.assertNotIn("entered CS Veh:", log)
                    self.assertNotRegex(log, r"selected CS .* CS: 000003")
                    # RANDOM only considers fast stations.
                    if strategy != "RANDOM":
                        self.assertIn("CS 000003 reason=unavailable", log)
                    self.assertNotRegex(log, re.compile(r"search CS .*\b(nan|inf)\b", re.I))
                    self.assertIn("CS: nullpt", log)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
