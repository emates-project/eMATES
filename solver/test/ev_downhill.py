"""Replay the flat approach and four elevation profiles measured in #53."""

import csv
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from routing_fixture import rows


class DownhillTest(unittest.TestCase):
    def net_wh(self, elevation, regen=None):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            (case / "network.txt").write_text("0,11,1\n1,1111,0,10\n10,11,1\n")
            (case / "mapPosition.txt").write_text(f"0,0,0,0\n1,200,0,0\n10,2200,0,{elevation}\n")
            (case / "unsignalizedIntersection.txt").write_text("1\n")
            (case / "init.txt").write_text(
                f"NUM_THREAD=1\nFLAG_OUTPUT_EV_LINK_ENERGY=true\n"
                f"RESULT_RUN_INFO_FILE={os.devnull}\nINTERVAL_RENEW_LINK_FLOW=10\n")
            (case / "vehicleFamily.txt").write_text(
                "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n")
            (case / "csList.txt").write_text("")
            (case / "fixedGenerateTable.txt").write_text("1000,0,10,8-1,0\n")
            if regen is not None:
                (case / "evDrivetrain.txt").write_text(f"8-1,REGEN,0,0,0,{regen},synthetic\n")
            run = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-t", "200000", "-s", "-m", "-L",
                 "--gen-ev", "--no-generate-random-vehicle",
                 "--no-cache-routing-read", "--no-cache-routing-write"],
                cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertEqual(run.returncode, 0, run.stdout[-2000:])
            trip, = rows(case / "result" / "vehicleTrip.txt")
            self.assertEqual(len(trip), 19, trip)
            self.assertEqual(trip[13:15], ["000000", "000010"])
            self.assertEqual(trip[16], "")  # No station charging.
            # Seed 1 starts at 80% of 50 kWh. The CSV rounds SoC to six digits.
            net = (0.8 - float(trip[17])) * 50000
            with (case / "result" / "evLinkEnergy.csv").open() as f:
                legs = list(csv.DictReader(f))
            self.assertEqual(len(legs), 3)
            self.assertEqual([row["to_id"] for row in legs], ["", "000010", ""])
            self.assertTrue(all(row["count"] == "1" and row["closed"] == "1" for row in legs))
            self.assertAlmostEqual(sum(float(row["net_wh"]) for row in legs), net, delta=0.05)
            for row in legs:
                self.assertEqual(row["net_mean_wh"], row["net_wh"])
                self.assertEqual(float(row["net_variance_wh2"]), 0)
                self.assertAlmostEqual(float(row["net_wh"]), float(row["propulsion_wh"])
                                       + float(row["auxiliary_wh"])
                                       - float(row["accepted_regen_wh"]) - float(row["unmet_wh"]))
            if regen:
                self.assertLess(float(legs[-1]["net_wh"]), 0)
            return net

    def test_legacy_profiles(self):
        for elevation, expected in ((0, 325.835), (-40, 164.254), (-100, 152.609), (-200, 136.247)):
            with self.subTest(elevation=elevation):
                self.assertAlmostEqual(self.net_wh(elevation), expected, delta=0.05)

    def test_constant_recovery(self):
        # Replace the measured 24.660 Wh of legacy recovery with 60% of all
        # negative wheel work. Drive and auxiliary consumption stay unchanged.
        expected = 136.247 + 24.660 - 0.6 * 668.120
        self.assertAlmostEqual(self.net_wh(-200, regen=0.6), expected, delta=0.05)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
