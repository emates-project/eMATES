"""Required and optional road-network references on Data1 (#132)."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
NETWORK = (DATA / "network.txt").read_text().strip()
POSITIONS = (DATA / "mapPosition.txt").read_text().strip()


class NetworkReferences(unittest.TestCase):
    def simulate(self, *, errors=(), warnings=(), **files):
        with tempfile.TemporaryDirectory() as directory:
            case = Path(directory) / "Data1"
            shutil.copytree(DATA, case)
            cache = case / "cache" / "route.txt"
            cache.parent.mkdir(exist_ok=True)
            cache.write_bytes(b"previous cache")
            for name, text in files.items():
                (case / (name + ".txt")).write_text(text + "\n")
            args = [EXE, "-d", case.as_posix() + "/", "-c", "1", "-r", "1",
                    "-t", "1000", "-s", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--cache-routing-write"]
            result = subprocess.run(args, cwd=case, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=10,
                                    env=dict(os.environ, OMP_NUM_THREADS="1"),
                                    encoding="utf-8", errors="replace")
            log = result.stdout
            shapes = [case / "result" / name for name in ("nodeShape.txt", "linkShape.txt")]
            self.assertEqual(result.returncode, 1 if errors else 0, log[-2000:])
            for message in errors + warnings:
                self.assertIn(message, log)
            self.assertNotIn("is not an IntersectionBuilder", log)
            if errors:
                self.assertEqual(cache.read_bytes(), b"previous cache")
                self.assertNotIn("Time: 1 [s]", log)
                self.assertFalse(any(shape.exists() for shape in shapes))
                return
            self.assertIn("Time: 1 [s]", log)
            self.assertIn(b"|network:", cache.read_bytes())
            for shape in shapes:
                self.assertGreater(shape.stat().st_size, 0)
            return [shape.read_bytes() for shape in shapes]

    def test_required_neighbor(self):
        for neighbor, message in (("999", "next Intersection[000999]"),
                                  ("", "invalid neighbor []"),
                                  ("0000000", "invalid neighbor [0000000]"),
                                  ("0x", "invalid neighbor [0x]")):
            with self.subTest(neighbor=neighbor):
                self.simulate(network="# header\n\n" + NETWORK.replace("1,32,0", "1,32," + neighbor),
                              errors=("network.txt line 4", message, "of Intersection[000001]"))

    def test_adjacency_integrity(self):
        self.simulate(network=NETWORK.replace("1,32,0", "1,32,1"),
                      errors=("network.txt line 2", "is a self reference"))
        self.simulate(network=NETWORK.replace("1,32,0", "1,3232,0,000000"),
                      errors=("network.txt line 2", "Intersection[000000]", "is duplicated"))
        self.simulate(network=NETWORK.replace("1,32,0", "1,3232,0,2"),
                      errors=("network.txt line 2", "Intersection[000001] missing reverse "
                              "adjacency at Intersection[000002] (line 3)"))

    def test_optional_references(self):
        baseline = self.simulate()
        shape = self.simulate(intersectionStruct="999,1,1\n999,2,2",
                              sectionStruct="999,1,3.5,1,0,0,0",
                              mapPosition=POSITIONS + "\n999,50,0",
                              warnings=("WARNING: intersection struct - IntersectionBuilder[000999]",
                                        "WARNING: section struct - section builder[000001000999]",
                                        "mapPosition.txt line 6: Intersection[000999] not found"))
        self.assertEqual(shape, baseline)

    def test_duplicate_ids(self):
        self.simulate(network=NETWORK + "\n# repeated node\n\n000001,32,0",
                      errors=("network.txt line 8: duplicate Intersection[000001]", "first line 2"))
        self.simulate(mapPosition=POSITIONS + "\n# repeated position\n\n000001,-170,0,0",
                      errors=("mapPosition.txt line 8: duplicate position for Intersection[000001]",
                              "first line 2"))

    def test_missing_origin(self):
        self.simulate(network="# network\n\n" + NETWORK,
                      mapPosition=POSITIONS.split("\n", 1)[1],
                      errors=("mapPosition.txt: missing position for Intersection[000000]",
                              "network.txt line 3"))

    def test_invalid_coordinate(self):
        for row in ("0,nan,0", "0,0x,0", "0,0,1e999", "0,0,0,inf"):
            with self.subTest(row=row):
                self.simulate(mapPosition=row + "\n" + POSITIONS.split("\n", 1)[1],
                              errors=("mapPosition.txt line 1: invalid position for Intersection[000000]",))

    def test_origin_and_default_elevation(self):
        rows = [line.rsplit(",", 1)[0] for line in POSITIONS.splitlines()]
        rows[0] = "000000,0,0 # explicit origin"
        self.assertEqual(self.simulate(mapPosition="\n".join(reversed(rows))), self.simulate())


if __name__ == "__main__":
    EXE = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
