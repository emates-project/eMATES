"""Check costs and EV reachability on one physical path compressed at two levels."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


def run_case(turns, narrow=True, stations=None, *, hill=False):
    # A narrow spur at 15 merges junctions 11, 15, 12, 14 into one rank-2 link.
    # A wide spur keeps the direct link at 11 and the aggregate over 12 and 14.
    spur, junction = ("11", "221122") if narrow else ("22", "222222")
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)

        def write(name, *rows):
            (case / (name + ".txt")).write_text("\n".join(rows) + "\n")

        write("network", "1,22,10", "10,222222,1,11,21", "11,2222,10,15",
              f"15,{junction},11,25,12", "12,2222,15,14", "14,2222,12,13",
              "13,222222,14,2,22", "2,22,13", "21,22,10", "22,22,13", f"25,{spur},15")
        # Two 10 km ramps at +/-10% lie inside the same rank-2 link.
        peak, foot, height = (10200, 20200, 1000) if hill else (400, 600, 0)
        write("mapPosition", "1,-300,0,0", "10,0,0,0", "11,200,0,0",
              f"15,{peak},0,{height}", f"12,{foot},0,0", f"14,{foot+200},0,0",
              f"13,{foot+400},0,0", f"2,{foot+700},0,0", "21,0,250,0",
              f"22,{foot+400},250,0", f"25,{peak},-250,{height}")
        write("unsignalizedIntersection", "10", "11", "15", "12", "14", "13")
        # Explicit relative directions vary the maneuver without changing link lengths.
        (case / "intersection").mkdir()
        for node, turn in zip((11, 12, 14), turns):
            reverse = {"l": "r", "r": "l", "s": "s"}[turn]
            write(f"intersection/{node:06d}", f"t,{turn}", f"{reverse},t",
                  "0,103", "1,102", "100,3", "101,2")
        write("fixedGenerateTable", "1000,1,2,8-1,0")
        write("vehicleFamily", "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.29,0.01,0.9,8")
        write("vehicleRoutingPrefRank", "2,1")
        write("vehicleRoutingParam", "1,0,0,0,0,0,0")
        env = dict(os.environ, OMP_NUM_THREADS="1", EMATES_TEST_TURNS=turns)
        if hill:
            env["EMATES_TEST_HILL"] = "1"
            write("evAuxiliary", "8-1,0")
            # Constant-speed descent needs an explicit recovery efficiency.
            write("evDrivetrain", "8-1,REGEN,0,0,0,0.9,synthetic")
        if narrow:
            env["EMATES_TEST_NARROW"] = "1"
        if stations is not None:
            env["EMATES_TEST_STATIONS"] = str(stations)
        if stations:
            rows = ("11,2,60,ALLOW,7,13", "12,2,60,ALLOW,30,45", "14,2,60,ALLOW,80,90")
            write("csList", *rows[:stations])
        write("init", "NUM_THREAD=1", "FLAG_GEN_EV=true",
              "FLAG_GEN_CS=" + ("true" if stations else "false"))
        result = subprocess.run(
            [DRIVER, "-d", tmp + "/", "-r", "1", "-c", "1", "-t", "4000",
             "-s", "-L", "--no-generate-random-vehicle", "--no-cache-routing-read",
             "--no-cache-routing-write", "--cache-routing-probability", "1" if hill else "0"],
            cwd=case, env=env,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30)
        if result.returncode or "RANKS OK" not in result.stdout:
            raise AssertionError(result.stdout)


class RoutingRanksTest(unittest.TestCase):
    def test_climb_before_recovery(self):
        run_case("sss", hill=True)

    def test_repeated_and_mixed_movements(self):
        for turns in ("sss", "lll", "rrr", "lrl"):
            with self.subTest(turns=turns):
                run_case(turns)

    def test_station_cost_across_ranks(self):
        for narrow in (False, True):
            for count in (0, 1, 3):
                with self.subTest(narrow=narrow, count=count):
                    run_case("sss", narrow, count)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
