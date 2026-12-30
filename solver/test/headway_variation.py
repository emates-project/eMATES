"""Check two identical queues with optional driver headway and start-delay variation."""
from collections import defaultdict, namedtuple
import csv
from itertools import combinations, groupby
import math
from pathlib import Path
import sys
import tempfile
import unittest

import benchmark_support as benchmark
from traffic_integrity import overlap


GREEN, END = 85000, 145000  # ms
PAIRS = 8
Run = namedtuple("Run", "pairs stops starts passes motion trips")


def replay(driver, width=None, delay=None, *, solo=False, seed=131):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        (p / "network.txt").write_text("0,22,1\n1,2222,0,2\n2,22,1\n")
        (p / "mapPosition.txt").write_text("0,-280,0,0\n1,0,0,0\n2,180,0,0\n")
        (p / "init.txt").write_text(
            "NUM_THREAD=1\nRUN_INFO_INTERVAL_MS=1000000\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n"
            "SPEED_LIMIT_SECTION=50\nSPEED_LIMIT_INTERSECTION=50\n"
            + ("" if width is None else f"DRIVER_HEADWAY_SPREAD_S={width}\n")
            + ("" if delay is None else f"DRIVER_START_DELAY_MAX_S={delay}\n"))
        if solo:
            (p / "unsignalizedIntersection.txt").write_text("1\n")
            demand = "1000,0,2,2-1,0\n"
        else:
            (p / "signals").mkdir()
            (p / "signals/000001.msf").write_text(f"0 86400000 {END} {GREEN} {END-GREEN}\n")
            (p / "signals/000001.msa").write_text("2\n2 0 2 2 0 2\n1 0 2 1 0 2\n")
            demand = "".join(f"{t*1000},0,2,2-1,0\n" * 2 for t in range(1, PAIRS+1))
        (p / "fixedGenerateTable.txt").write_text(demand)
        (p / "trafficCounter.txt").write_text("1,0,1,-0.01,10000\n")
        benchmark.simulate(driver, p, END, seed=seed, trace=True, counters=True)
        trips, states = benchmark.outcomes(p, END)
        expected = 1 if solo else 2 * PAIRS
        if (len(trips) != expected or states["exited"] != expected
                or any(r["actual_exit"] != "000002" for r in trips.values())):
            raise AssertionError("each vehicle must reach its requested destination")

        # 信号待ちの2車列を確認。車体の判定には交差点内と流出後も含める。
        # Verify both queues before release and check bodies throughout the run.
        stopped, starts = {}, {}
        with (p / "motion.csv").open() as f:
            for ms, tick in groupby(csv.DictReader(f), lambda r: int(r["ms"])):
                cars = list(tick)
                for r in cars:
                    decel = -float(r["accel"])
                    if (not math.isfinite(decel) or decel < -3.000001  # fixed type 2-1 [m/s²]
                            or decel > float(r["brake_limit_mps2"]) + 1e-6
                            or int(r["limits"]) or int(r["contacts"])):
                        raise AssertionError(f"unexpected braking or contact at {ms} ms, {r}")
                    if ms == GREEN - 100 and float(r["speed"]) < .1:
                        stopped[r["id"]] = r["lane"]
                    if ms >= GREEN and float(r["speed"]) > 0:
                        starts.setdefault(r["id"], ms)
                for a, b in combinations(cars, 2):
                    if overlap(a, b):
                        raise AssertionError(f"overlap at {ms} ms, {a['id']} and {b['id']}")
        if not solo and (set(stopped) != set(trips) or set(starts) != set(trips)):
            raise AssertionError("incomplete queue before green")

        passed = defaultdict(set)
        with (p / "result/inst/trcd000001.txt").open() as f:
            for t, lane, *_ in csv.reader(line for line in f if not line.startswith("#")):
                passed[lane].add(int(t))
        if not solo and sorted(map(len, passed.values())) != [PAIRS, PAIRS]:
            raise AssertionError("unequal discharge counts")
        simultaneous = 0 if solo else len(set.intersection(*passed.values()))
        return Run(simultaneous, stopped, starts, passed, (p / "motion.csv").read_bytes(),
                   (p / "result/vehicleTrip.txt").read_bytes())


class DriverHeadway(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.control = replay(DRIVER)

    def test_default(self):
        self.assertEqual(self.control.pairs, PAIRS)
        self.assertTrue(self.control == replay(DRIVER, 0, 0), "zero changed the baseline")
        self.assertTrue(self.control == replay(DRIVER, delay=.09), "sub-tick delay")

    def test_headway(self):
        varied = replay(DRIVER, width=.14)
        self.assertTrue(varied == replay(DRIVER, width=.14), "same seed changed the replay")
        self.assertLess(varied.pairs, self.control.pairs)

    def test_green_start(self):
        # 先頭の2台とも遅れゼロのこともある。複数シードで検査する。
        # Both lane leaders may draw zero. Check more than one seed.
        shifts = []
        for seed in (131, 132):
            control = self.control if seed == 131 else replay(DRIVER, seed=seed)
            delayed = replay(DRIVER, delay=.30, seed=seed)
            self.assertTrue(delayed == replay(DRIVER, delay=.39, seed=seed),
                            "round maximum down to full ticks")
            self.assertEqual(delayed.stops, control.stops)
            # 後続車に追加の遅れを課さず、先頭の反応分だけ車列全体をずらす。
            # Shift the entire queue by its leader's delay without stacking delays.
            for lane in control.passes:
                ids = [v for v, at in control.stops.items() if at == lane]
                offsets = {delayed.starts[v] - control.starts[v] for v in ids}
                self.assertEqual(len(offsets), 1)
                dt, = offsets
                self.assertIn(dt, (0, 100, 200, 300))
                self.assertEqual(delayed.passes[lane], {t + dt for t in control.passes[lane]})
                shifts.append(dt)
        self.assertGreater(len(set(shifts)), 1)

    def test_free_flow(self):
        self.assertTrue(replay(DRIVER, solo=True) == replay(DRIVER, .14, .30, solo=True))


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
