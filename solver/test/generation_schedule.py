"""Check when vehicles are generated, including vehicles queued at the origin."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"


def observe(table, end, fixed="", *, source="generateTable", factor=1):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        for name in ("network.txt", "mapPosition.txt"):
            shutil.copyfile(DATA / name, case / name)
        shutil.copytree(DATA / "signals", case / "signals")
        (case / "init.txt").write_text("NUM_THREAD=1\nFLAG_GEN_VEHICLE_EQUAL_INTERVAL=true\n"
                                       f"TABLED_OD_FACTOR={factor}\n")
        (case / (source + ".txt")).write_text(table)
        if source == "groupedGenerateTable":
            (case / "odGroup.txt").write_text("OD,7,1\n1,3\n")
        (case / "fixedGenerateTable.txt").write_text(fixed)
        (case / "inflowMonitor.txt").write_text("1,1\n")
        proc = subprocess.run(
            [SOLVER, "-d", tmp + "/", "-r", "1", "-t", str(end), "-s", "-L",
             "--no-generate-random-vehicle", "--no-cache-routing-read", "--no-cache-routing-write"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=60,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if proc.returncode:
            raise RuntimeError(proc.stdout[-1800:])
        rows = (case / "result/inst/iflw000001.txt").read_text().splitlines()
        records = [r.split(",") for r in rows if r and not r.startswith("#")]
        # Generation step and road entry are distinct when there is a queue.
        return [(int(r[2]), int(r[0])) for r in records]


class GenerationTest(unittest.TestCase):
    def test_equal_intervals(self):
        end = 60000
        for rate in (300, 600, 700, 900):
            with self.subTest(rate=rate):
                observed = observe(f"0,{end},1,3,{rate},2-1,0\n", end)
                count = (end * rate + 1800000) // 3600000
                self.assertEqual(len(observed), count)
                for i, (generated, entered) in enumerate(observed):
                    # Integer products avoid floating-point error at exact steps.
                    error = generated * rate - (2 * i + 1) * 1800000
                    self.assertGreaterEqual(error, 0)
                    self.assertLess(error, 100 * rate)
                    self.assertEqual(generated % 100, 0)
                    self.assertGreaterEqual(entered, generated)

    def test_all_table_formats(self):
        # 1800 veh/h scaled by 0.5 gives a 4 s interval. The fixed event
        # keeps its exact generation time and does not depend on the rate.
        for source, od in (("generateTable", "1,3"),
                           ("defaultGenerateTable", "1,3"),
                           ("groupedGenerateTable", "P,7,P,7")):
            for vehicle in ("20", "2-0"):
                with self.subTest(source=source, vehicle=vehicle):
                    row = f" 0, 12000,{od}, 1.8e3 ,{vehicle},0 # comment\n"
                    events = observe(row, 18000, fixed=f"14000,1,3,{vehicle},0\n",
                                     source=source, factor=0.5)
                    self.assertEqual([g for g, _ in events], [2000, 6000, 10000, 14000])

    def test_decimal_rate_at_inclusive_end(self):
        # At 316.8 veh/h, the sixth arrival lands exactly on 62,500 ms.
        for rate, expected in (("316.8", 6), ("316.799999", 5)):
            with self.subTest(rate=rate):
                events = observe(f"0,62500,1,3,{rate},2-1,0\n", 65000)
                self.assertEqual(len(events), expected)
                if expected == 6:
                    self.assertEqual(events[-1][0], 62500)

    def test_windows_and_queue(self):
        # Four events at 20, 60, 100 and 140 ms. The inclusive end need not
        # lie on the grid. The next row is too short even for half a gap.
        events = observe("0,140,1,3,90000,2-1,0\n"
                         "141,160,1,3,90000,2-1,0\n"
                         "181,201,1,3,90000,2-1,0\n", 30000,
                         fixed="100,1,3,2-1,0\n101,1,3,2-1,0\n")
        self.assertEqual(sorted(g for g, _ in events), [100] * 4 + [200] * 2 + [300])
        self.assertTrue(all(entry >= g for g, entry in events))
        self.assertTrue(any(entry > g for g, entry in events))


if __name__ == "__main__":
    SOLVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
