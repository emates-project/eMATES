"""Check optional intersection file blocks against a four-way junction."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
TABLE = "t,l,s,r\nr,t,l,s\ns,r,t,l\nl,s,r,t"


class IntersectionFileTest(unittest.TestCase):
    def build(self, content, error=None):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            for name in ("network.txt", "mapPosition.txt"):
                shutil.copyfile(DATA / name, case / name)
            shutil.copytree(DATA / "signals", case / "signals")
            (case / "intersection").mkdir()
            (case / "cache").mkdir()
            (case / "intersection/000000.txt").write_text(content, encoding="ascii")
            proc = subprocess.run(
                [EXE, "-d", tmp + "/", "-r", "1", "-c", "1", "-t", "1000",
                 "-s", "--no-generate-random-vehicle", "--no-cache-routing-read",
                 "--cache-routing-write"], cwd=case, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, timeout=10, encoding="utf-8", errors="replace")
            if error:
                self.assertEqual(proc.returncode, 1, proc.stdout[-2000:])
                self.assertIn(error, proc.stdout)
                return
            self.assertEqual(proc.returncode, 0, proc.stdout[-2000:])
            self.assertNotIn("lane connectivity error", proc.stdout)
            rows = (case / "result/nodeShape.txt").read_text().splitlines()
            self.assertEqual(rows[1], "000000")
            self.assertEqual(int(rows[3]), 8)
            vertices = [tuple(map(float, row.split(","))) for row in rows[4:12]]
            # The route-cache network key includes every direction and lane.
            header = (case / "cache/route.txt").read_text().splitlines()[0]
            self.assertIn("|network:", header)
            return vertices, header

    def test_direction_case(self):
        reference = self.build(TABLE)
        for content in (TABLE.upper(), "# direction table\n  T, l, S, r # west\n\n"
                        "R,t,L,s\ns,R,t,L\nL,s,r,T\n"):
            with self.subTest(content=content):
                self.assertEqual(self.build(content), reference)

    def test_direction_errors(self):
        for content, location in (
            ("X" + TABLE[1:], "1, column 1"),
            (TABLE.replace("r,t,l,s", "r,t,?,s"), "2, column 3"),
            (TABLE.replace("s,r,t,l", "s,r,L,l"), "3, column 3"),
            (TABLE.replace("l,s,r,t", "l,,r,t"), "4, column 2"),
            (TABLE.replace("l,s,r,t", "l,s,rr,t"), "4, column 3"),
            (TABLE.replace("l,s,r,t", "l,s,r"), "4 requires 4 values, got 3"),
            (TABLE.replace("l,s,r,t", "l,s,r,t,t"), "4 requires 4 values, got 5"),
            (TABLE.rsplit("\n", 1)[0], "4 requires 4 values, got 0"),
        ):
            with self.subTest(content=content):
                self.build(content, "file(000000.txt), relative direction row " + location)

    def test_incomplete_vertex_block(self):
        for connections in ("0,203\n", "0,203\n1,204\n"):
            for gap in ("", "\n# optional block\n"):
                with self.subTest(connections=connections, gap=gap):
                    self.build(connections + gap + "vertex\n1,2,3",
                               "must have 8 vertexes, but 1 vertexes")

    def test_explicit_coordinates(self):
        vertices = [(-20, 10, 0), (-20, -10, 0), (-10, -20, 0), (10, -20, 0),
                    (20, -10, 0), (20, 10, 0), (10, 20, 0), (-10, 20, 0)]
        rows = "\n".join(",".join(map(str, point)) for point in vertices)
        # Connect all three inputs on each border to the two opposite outputs.
        straight = "".join(f"{100*i+j},{100*((i+2)%4)+3+min(j, 1)}\n"
                           for i in range(4) for j in range(3))
        for blocks in ("", straight, straight + "0,103\n", TABLE.upper() + "\n" + straight):
            with self.subTest(blocks=blocks):
                actual, _ = self.build("# junction\n" + blocks + "VeRtEx # offsets\n\n" + rows)
                self.assertEqual(actual, vertices)


if __name__ == "__main__":
    EXE = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
