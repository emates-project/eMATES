"""Check monitor identity, single-slot placements and per-site output on Data1."""
import csv
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
SITES = {
    "trafficCounter": ("1,0,50,30000", "2,0,50,30000"),
    "linkFlowMonitor": ("1,0", "2,0"),
    "inflowMonitor": ("1", "2"),
    "convoyMonitor": ("1,0", "2,0"),
}
VEHICLES = "1000,1,3,20,0\n8000,1,3,20,0\n25000,2,4,20,0\n"


class MonitorInputTest(unittest.TestCase):
    def simulate(self, *, error=None, flags=(), queues=False, duration=130000, **overrides):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            for name in ("network.txt", "mapPosition.txt"):
                shutil.copy(DATA / name, case)
            shutil.copytree(DATA / "signals", case / "signals")
            settings = "NUM_THREAD=1\n"
            if queues:
                settings += "FLAG_OUTPUT_LANE_QUEUES=true\n"
            (case / "init.txt").write_text(settings)
            (case / "fixedGenerateTable.txt").write_text(VEHICLES)
            for name, (first, second) in SITES.items():
                row = overrides.get(name, "2," + second)
                (case / (name + ".txt")).write_text(
                    f"# sites\n1,{first} # first site\n\n# another site\n{row}\n")

            result = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-t", str(duration), "-s", "-L",
                 "--no-generate-random-vehicle", *flags], cwd=case,
                env=dict(os.environ, OMP_NUM_THREADS="1"), timeout=30,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            log = result.stdout
            files = {f.stem: f.read_text() for f in (case / "result/inst").glob("*.txt")}
            if error:
                self.assertEqual(result.returncode, 1, log[-1500:])
                self.assertIn(next(iter(overrides)) + ".txt:5:", log)
                self.assertIn(error + ", first registered on line 2", log)
                self.assertNotRegex(log, r"(?m)^Time:")
                self.assertFalse(files, files.keys())
            else:
                self.assertEqual(result.returncode, 0, log[-1500:])
                self.assertIn(f"Time: {duration // 1000} [s]", log)
                files["trips"] = (case / "result/vehicleTrip.txt").read_text()
                for f in (case / "result/inst").glob("queue*.csv"):
                    files[f.stem] = list(csv.DictReader(f.read_text().splitlines()))
            return files

    def test_lane_queues_do_not_change_traffic(self):
        old = self.simulate(duration=150000)
        new = self.simulate(duration=150000, queues=True)
        self.assertNotIn("queue000001", old)
        self.assertEqual(old["trips"], new["trips"])
        self.assertEqual(old["cnvy000002"], new["cnvy000002"])
        self.assertTrue(any(int(r["queued_ms"]) > 0 for r in new["queue000002"]))
        for i in (1, 2):
            rows = new[f"queue{i:06d}"]
            lanes = {r["lane"] for r in rows}
            self.assertGreater(len(lanes), 1)
            for lane in lanes:
                obs = [r for r in rows if r["lane"] == lane]
                self.assertEqual([(r["start_ms"], r["end_ms"], r["closed"]) for r in obs],
                                 [("0", "140000", "1"), ("140000", "150000", "0")])
                self.assertEqual(obs[0]["from"], f"{i:06d}")
                self.assertEqual(obs[0]["to"], "000000")
                self.assertEqual(int(obs[-1]["count"]), 0)
                self.assertEqual(float(obs[-1]["max_length_m"]), 0)

    def test_same_id_within_one_kind(self):
        for name, (_, site) in SITES.items():
            for duplicate in ("1", "000001"):
                with self.subTest(name=name, duplicate=duplicate):
                    self.simulate(error="duplicate ID=000001",
                                  **{name: duplicate + "," + site})

    def test_single_slot_conflicts(self):
        for name, site, reason in [
            ("linkFlowMonitor", "000001,000000", "directed link 000001->000000"),
            ("inflowMonitor", "000001", "origin 000001"),
        ]:
            for flags in ((), ("--no-output-monitor-d", "--no-output-monitor-s")):
                with self.subTest(name=name, flags=flags):
                    self.simulate(error="ID=000002 conflicts on " + reason,
                                  flags=flags, **{name: "2," + site})

    def test_distinct_sites_and_ids_shared_across_kinds(self):
        files = self.simulate()
        for prefix, counts in (("trcs", (4, 4)), ("cnvy", (4, 4)),
                               ("lnfd", (2, 1)), ("iflw", (2, 1))):
            for i, count in enumerate(counts, 1):
                key = f"{prefix}{i:06d}"
                rows = [s for s in files[key].splitlines() if not s.startswith("#")]
                self.assertEqual(len(rows), count, key)

    def test_reverse_link_and_multiple_monitors_on_a_section(self):
        files = self.simulate(linkFlowMonitor="2,0,1", convoyMonitor="2,1,0",
                              trafficCounter="2,1,0,60,30000")
        self.assertIn("is_up(0)", files["lnfd000001"])
        self.assertIn("is_up(1)", files["lnfd000002"])
        self.assertEqual(files["cnvy000001"], files["cnvy000002"])
        for key in ("trcd000001", "trcd000002"):
            rows = [s for s in files[key].splitlines() if not s.startswith("#")]
            self.assertEqual(len(rows), 2, key)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
