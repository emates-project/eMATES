"""Check both departure lanes immediately around the 25 m exclusion threshold."""
import itertools
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from lane_preparation import prepare


class OriginExclusion(unittest.TestCase):
    def test_active_change_only(self):
        for stage, position in itertools.product(("before", "active", "after"),
                                                  ("24.999", "25", "25.001")):
            with self.subTest(stage=stage, position=position), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                prepare(case, "right", 58, "2-1", 10, 3, False)
                (case / "fixedGenerateTable.txt").write_text("1000,0,3,2-1,0\n" * 2)
                env = dict(os.environ, OMP_NUM_THREADS="1", EMATES_TEST_STAGE=stage,
                           EMATES_TEST_POSITION=position)
                proc = subprocess.run(
                    [DRIVER, "-d", tmp + "/", "-t", "1300", "-s", "-L", "-r", "1",
                     "--no-generate-random-vehicle", "--no-cache-routing-read",
                     "--no-cache-routing-write"], cwd=case, env=env, timeout=20,
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                self.assertEqual(proc.returncode, 0, proc.stdout[-1800:])


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
