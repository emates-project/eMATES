"""Run with python3 solver/test/fast_charging.py build/solver/advmates-calc."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data3"


def first_choice(time_weight, power_kw=60, *, settings="", ports=2, strategy="COST", site=None):
    """Insert a vacant two-port station between 16 and 10 on Data3."""
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        shutil.copytree(DATA / "signals", case / "signals")
        for name, changes in (
            ("network.txt", {10: "10,21,19", 16: "16,212121,19,18,3", 19: "19,1111,16,10"}),
            # The extra distance to 4 outweighs 1,800 s at weight 1, but not at 6.
            ("mapPosition.txt", {4: "4,3000,0,0", 10: "10,100,-300,0", 19: "19,100,-200,0"}),
        ):
            rows = {int(row.split(",")[0]): row for row in
                    (DATA / name).read_text().splitlines() if row.strip()}
            rows.update(changes)
            (case / name).write_text("\n".join(rows.values()) + "\n")
        unsignaled = "unsignalizedIntersection.txt"
        (case / unsignaled).write_text((DATA / unsignaled).read_text().rstrip() + "\n19\n")
        (case / "init.txt").write_text(
            f"NUM_THREAD=1\nRECEIVE_WAITING_INFO_RATE=0\nCS_SEARCH_STRATEGY_ORDINAL={strategy}\n"
            "FLAG_OUTPUT_RUN_INFO=false\n"
        )
        (case / "csList.txt").write_text(f"# station\n19,{ports},{power_kw}{settings}\n")
        if site is not None:
            with (case / "init.txt").open("a") as f:
                f.write("CS_SITE_POWER_FILE=site.txt\n")
            (case / "site.txt").write_text(site)
        (case / "vehicleFamily.txt").write_text(
            "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n"
        )
        (case / "fixedGenerateTable.txt").write_text("1000,0,4,8-1,0\n")
        (case / "vehicleRoutingParam.txt").write_text(f"1,0,0,0,0,{time_weight},0\n")
        result = subprocess.run(
            [EXE, "-d", tmp + "/", "-r", "107", "-t", "100000", "-s", "-m", "-L",
             "--no-generate-random-vehicle", "--gen-ev",
             "--no-cache-routing-read", "--no-cache-routing-write"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60,
        )
        if result.returncode:
            raise RuntimeError(result.stdout)
        lines = []
        for line in result.stdout.splitlines():
            lines.append(line)
            if line.startswith("selected CS "):
                return "\n".join(lines)
        raise AssertionError(result.stdout)


class FastChargingTest(unittest.TestCase):
    def test_site_limit(self):
        log = first_choice(1, site="# aggregate kW\n19, 30\n")
        charge = re.search(r"search CS .* CS 000019 .* ChgTime (\S+)", log)
        self.assertIsNotNone(charge, log)
        self.assertAlmostEqual(float(charge[1]), 3600, delta=25)
        self.assertIn("CS 000019 reason=unavailable", first_choice(0, site="19,0"))
        for row in ("19,-1", "19,NaN", "19,5kw", "19,5,", "19,5\n000019,4", "90,5"):
            with self.subTest(row=row), self.assertRaisesRegex(RuntimeError, "site.txt line"):
                first_choice(0, site=row)

    def test_empty_station(self):
        # Seed 107 starts at 20%. Adding 30 kWh at 60 kW takes 1,800 s,
        # plus a small amount for energy consumed before the first decision.
        for weight, target in ((0, "000019"), (1, "000019"), (6, "000004")):
            with self.subTest(weight=weight):
                log = first_choice(weight)
                charge = re.search(r"search CS .* CS 000019 .* ChgTime (\S+)", log)
                self.assertIsNotNone(charge, log)
                self.assertAlmostEqual(float(charge[1]), weight * 1800, delta=weight * 10)
                self.assertRegex(log, rf"selected CS Veh: \d+ CS: {target}\b")

    def test_waiting_spaces_do_not_add_ports(self):
        for extra in ("0", "3"):
            log = first_choice(1, settings=f",AUTO,0,0,BATTERY,1,{extra}")
            self.assertIn("selected CS Veh: 000000 CS: 000019", log)

    def test_power_reference(self):
        # 60 kW AC at 90% efficiency and 54 kW battery-side both supply
        # the same 30 kWh in 2,000 s, plus the small approach energy.
        forecasts = []
        for kw, settings in ((54, ""), (60, ",AUTO,0,0,AC,0.9"),
                             (54, ",AUTO,0,0,BATTERY,0.9")):
            with self.subTest(settings=settings):
                log = first_choice(1, kw, settings=settings)
                charge = re.search(r"search CS .* CS 000019 .* ChgTime (\S+)", log)
                self.assertIsNotNone(charge, log)
                forecasts.append(float(charge[1]))
                self.assertAlmostEqual(forecasts[-1], 2000, delta=12)
        self.assertEqual(len(set(forecasts)), 1)

    def test_unavailable_even_with_zero_weight(self):
        for ports, power in ((2, 0), (0, 60)):
            for strategy in ("COST", "SUM_COST", "WAITING_SUM_COST", "EUCLID", "RANDOM"):
                with self.subTest(ports=ports, strategy=strategy):
                    log = first_choice(0, power_kw=power, ports=ports, strategy=strategy)
                    self.assertIn("csList.txt line 2 CS[000019]: charging unavailable "
                                  f"(capacity={ports}, rated power={power} kW)", log)
                    self.assertIn("CS 000019 reason=unavailable", log)
                    target = "nullpt" if strategy == "RANDOM" else "000004"
                    self.assertRegex(log, rf"selected CS Veh: \d+ CS: {target}\b")
                    self.assertNotRegex(log, re.compile(r"search CS .*\b(nan|inf)\b", re.I))


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
