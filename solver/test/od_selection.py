"""Check positive support in trip records, not exact finite-sample shares."""
import csv
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class ODSelection(unittest.TestCase):
    def destinations(self, mode, order):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            source = Path(__file__).resolve().parents[2] / "examples" / "Data1"
            for name in ("network.txt", "mapPosition.txt"):
                shutil.copyfile(source / name, case / name)
            shutil.copytree(source / "signals", case / "signals")
            (case / "init.txt").write_text(
                "NUM_THREAD=1\nDEFAULT_TRAFFIC_VOLUME_NARROW=1\n"
                "DEFAULT_TRAFFIC_VOLUME_NORMAL=1\nDEFAULT_TRAFFIC_VOLUME_WIDE=1\n"
                "FLAG_GEN_VEHICLE_EQUAL_INTERVAL=true\n", encoding="ascii")
            if mode == "N":
                (case / "generateTable.txt").write_text(
                    "0,300000,1,******,1800,2-1,0\n", encoding="ascii")
            else:
                kind, od = ("D", "N,1,G,1") if mode == "G" else ("OD", "P,1,P,1")
                members = "".join(("1," if mode == "P" else "") + str(i) + "\n"
                                  for i in order)
                (case / "odGroup.txt").write_text(
                    f"{kind},1,3\n{members}", encoding="ascii")
                (case / "groupedGenerateTable.txt").write_text(
                    f"0,300000,{od},1800,2-1,0\n", encoding="ascii")
            subprocess.run([EXE, "-d", tmp + "/", "-r", "1", "-t", "300000",
                            "-m", "-s", "--no-generate-random-vehicle",
                            "--no-cache-routing-read", "--no-cache-routing-write"],
                           check=True, cwd=case, env=dict(os.environ, OMP_NUM_THREADS="1"),
                           stdout=subprocess.DEVNULL, timeout=30)
            with (case / "result" / "vehicleTrip.txt").open() as stream:
                return {int(r[6]) for r in csv.reader(stream)
                        if r and not r[0].startswith("#") and int(r[5]) == 1}

    def test_equal_candidates(self):
        for mode in ("G", "P", "N"):
            for order in ((2, 3, 4), (4, 3, 2)):
                with self.subTest(mode=mode, order=order):
                    self.assertEqual(self.destinations(mode, order), set(order))
                if mode == "N":
                    break


if __name__ == "__main__":
    EXE = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
