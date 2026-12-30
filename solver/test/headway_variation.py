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
YELLOW, STOP, RESUME = GREEN + 10000, GREEN + 14500, GREEN + 26000
PAIRS = 8
Run = namedtuple("Run", "pairs stops starts passes motion trips")


def replay(driver, width=None, delay=None, *, solo=False, seed=131, pulse=False, settings=()):
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)
        (p / "network.txt").write_text("0,22,1\n1,2222,0,2\n2,22,1\n")
        (p / "mapPosition.txt").write_text("0,-280,0,0\n1,0,0,0\n2,180,0,0\n")
        (p / "init.txt").write_text(
            "NUM_THREAD=1\nRUN_INFO_INTERVAL_MS=1000000\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n"
            "SPEED_LIMIT_SECTION=50\nSPEED_LIMIT_INTERSECTION=50\n"
            + "".join(line + "\n" for line in settings)
            + ("" if width is None else f"DRIVER_HEADWAY_SPREAD_S={width}\n")
            + ("" if delay is None else f"DRIVER_START_DELAY_MAX_S={delay}\n"))
        if solo:
            (p / "unsignalizedIntersection.txt").write_text("1\n")
            demand = "1000,0,2,2-1,0\n"
        else:
            (p / "signals").mkdir()
            red, green, yellow = "2 0 2", "1 0 2", "3 0 2"
            phases = [(0, red), (GREEN, green)]
            if pulse:
                phases.extend([(YELLOW, yellow), (STOP, red), (RESUME, green)])
            times = [t for t, _ in phases] + [END]
            durations = " ".join(str(b-a) for a, b in zip(times, times[1:]))
            (p / "signals/000001.msf").write_text(f"0 86400000 {END} {durations}\n")
            (p / "signals/000001.msa").write_text(
                f"{len(phases)}\n" + "".join(f"{c} {c}\n" for _, c in phases))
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


def discharge(run):
    # 停止線を越えた前端と検出器での中心通過を区別する。
    # Classify front crossings separately from centre passages at the counter.
    front = {}
    for row in csv.DictReader(run.motion.decode().splitlines()):
        if row["road"] != "000000000001" or float(row["room"]) < float(row["length"]) / 2 - 1e-8:
            front.setdefault(row["id"], int(row["ms"]))
    if set(front) != set(run.stops) or min(front.values()) < GREEN:
        raise AssertionError("missing or early front crossing")
    if any(STOP <= t < RESUME for t in front.values()):
        raise AssertionError("front crossed during red")
    green = sum(t < YELLOW for t in front.values())
    yellow = sum(YELLOW <= t < STOP for t in front.values())
    return green, yellow, len(front) - green - yellow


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

    def test_discharge_by_phase(self):
        # 青開始の遅れと追従車頭時間を独立に切り替え、黄を含む短い放流を確認。
        # Toggle each driver trait separately, keeping the signal and demand fixed.
        cfg = ("FLAG_YELLOW_LOGIT=true", "FLAG_YELLOW_CLEARANCE=true")
        start = {}
        for width in (0, .14):
            for delay in (0, .3):
                with self.subTest(width=width, delay=delay):
                    run = replay(DRIVER, width, delay, seed=132, pulse=True, settings=cfg)
                    counts = discharge(run)
                    self.assertTrue(all(counts), counts)
                    first = {lane: min(run.starts[i] for i, l in run.stops.items() if l == lane)
                             for lane in run.passes}
                    self.assertTrue(all(GREEN <= t <= GREEN + 1000 * delay for t in first.values()))
                    if not width:
                        start[delay] = first
                    self.assertEqual(first, start[delay])
                    print("width, delay, green, yellow, next green:", width, delay, *counts)

    def test_yellow_reaction_and_green_restart(self):
        # 黄の判断距離を変えても、先頭の発進反応と青中の通過を変えない。
        # A change of yellow decision distance must not retime the preceding green.
        cfg = ("FLAG_YELLOW_LOGIT=true", "FLAG_YELLOW_CLEARANCE=true")
        runs = [replay(DRIVER, .14, .3, seed=132, pulse=True,
                       settings=cfg + (f"YELLOW_REACTION_TIME={value}",)) for value in (1., 1.1)]
        self.assertEqual(runs[0].starts, runs[1].starts)
        self.assertEqual(discharge(runs[0])[0], discharge(runs[1])[0])
        for run in runs:
            self.assertGreater(discharge(run)[1], 0)

    def test_free_flow(self):
        self.assertTrue(replay(DRIVER, solo=True) == replay(DRIVER, .14, .30, solo=True))


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
