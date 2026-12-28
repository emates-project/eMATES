"""Check speed-limit events and link observations on the Data1 network."""

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from traffic_counter import DATA1_PASSENGER_FRACTION, rows, simulate


class SpeedLimitCase(unittest.TestCase):
    def run_case(self, limits, *, departures=(1000,), duration=130000, monitors=(),
                 signals=False, checks=(), settings="", error=None):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        case = Path(tmp.name)
        (case / "speedLimit.txt").write_text("".join(line + "\n" for line in limits))
        (case / "linkFlowMonitor.txt").write_text(
            "".join(f"{i},{a},{b}\n" for i, (a, b) in enumerate(monitors, 1)))
        vehicles = "".join(f"{ms},1,3,20,0\n" for ms in departures)
        settings += f"FLAG_INPUT_SIGNAL={str(signals).lower()}\nINTERVAL_RENEW_LINK_FLOW=120\n"
        with patch.dict(os.environ, EMATES_TEST_SPEED_LIMITS=" ".join(checks)):
            proc = simulate(case, vehicles, "", "--no-cache-routing-read", "--no-cache-routing-write",
                            exe=EXE, duration=duration, settings=settings)
        if error:
            self.assertEqual(proc.returncode, 1, proc.stdout[-1500:])
            self.assertIn(error, proc.stdout)
            return
        self.assertEqual(proc.returncode, 0, proc.stdout[-1500:])
        if checks:
            self.assertIn("SPEED_LIMITS OK", proc.stdout)
        return case / "result"


class LinkFlowTest(SpeedLimitCase):
    def test_directional_costs(self):
        # Without traffic each turn's routing time must use its own updated limit.
        limits = ("40000,200000,1,0,20", "40000,200000,2,0,40", "120000,200000,2,0,30")
        self.run_case(limits, departures=(), checks=(
            "39900,1,0,60", "40000,1,0,20", "40000,2,0,40", "40000,0,1,60",
            "120000,1,0,20", "120000,2,0,30"))

    def test_signal_cycle(self):
        # Data1 starts its second signal cycle at 140 s.
        limits = ("140000,200000,1,0,20", "140000,200000,2,0,40")
        result = self.run_case(limits, monitors=((1, 0),), signals=True, duration=150000)
        detail, = rows((result / "inst/lnfd000001.txt").read_text())
        self.assertLess(int(detail[0]), 140000)
        summary, = rows((result / "inst/lnfs000001.txt").read_text())
        self.assertEqual(int(summary[0]), 140000)
        self.assertAlmostEqual(float(summary[1]) * 140 / 3600, DATA1_PASSENGER_FRACTION,
                               delta=1e-4)

    def test_coincident_updates(self):
        first = "40000,200000,1,0,20"
        second = "40000,200000,2,0,40"
        cases = (
            ("control", (), [120000]),
            ("one", (first,), [40000, 120000]),
            ("two", (first, second), [40000, 120000]),
            ("reversed", (second, first), [40000, 120000]),
            ("later", (first, "40100,200000,2,0,40"), [40000, 40100, 120000]),
            ("periodic", ("120000,200000,1,0,20",), [120000]),
            ("near", ("119900,200000,1,0,20",), [119900, 120000]),
        )
        summaries = {}
        for name, limits, times in cases:
            with self.subTest(name=name):
                result = self.run_case(limits, monitors=((1, 0), (2, 0)))
                trip, = rows((result / "vehicleTrip.txt").read_text())
                self.assertEqual(int(trip[3]), 24000)
                detail, = rows((result / "inst/lnfd000001.txt").read_text())
                self.assertEqual(detail[2], trip[0])
                a, b = [rows((result / "inst" / f"lnfs{i:06d}.txt").read_text())
                        for i in (1, 2)]
                summaries[name] = (a, b)
                for records in (a, b):
                    self.assertEqual([int(r[0]) for r in records], times)
                # The sole car has cleared the entire link before the first
                # update. Integrate veh/h over actual, unequal windows.
                volume = sum(float(r[1]) * (int(r[0]) - start) / 3600000
                             for start, r in zip([0] + times[:-1], a))
                self.assertAlmostEqual(volume, DATA1_PASSENGER_FRACTION, delta=1e-4)
                self.assertAlmostEqual(float(a[0][1]),
                                       DATA1_PASSENGER_FRACTION * 3600000 / times[0], delta=1e-4)
                # Empty later windows report the limit of each incoming road.
                if len(times) > 1:
                    self.assertEqual(float(a[-1][3]), 20)
                    self.assertEqual(float(b[-1][3]), 40 if len(limits) == 2 else 60)
        self.assertEqual(summaries["two"], summaries["reversed"])


class SpeedWindowTest(SpeedLimitCase):
    def test_manual_example(self):
        manual = Path(__file__).resolve().parents[2] / "doc/manual/inputs.md"
        sample = manual.read_text(encoding="utf-8").split("<!-- speedLimit.txt -->\n```csv\n")[1]
        limits = sample.split("\n```")[0].splitlines()
        self.run_case(limits, departures=(), checks=(
            "0,1,0,30", "30000,1,0,20", "30000,0,1,60", "60000,1,0,30", "120000,1,0,60"))

    def test_travel_times(self):
        departures = (1000, 120000, 200000)
        cases = (
            ((), [23000, 23000, 23000]),
            (((0, 60000, 20),), [54700, 23000, 23000]),
            (((100000, 150000, 20),), [23000, 41400, 23000]),
            (((100000, 150000, 20), (150000, 86400000, 60)), [23000, 41400, 23000]),
        )
        for periods, expected in cases:
            with self.subTest(periods=periods):
                limits = [f"{start},{end},{a},{b},{kmh}" for start, end, kmh in periods
                          for a, b in ((1, 0), (0, 1), (0, 3), (3, 0))]
                result = self.run_case(limits, departures=departures, duration=300000)
                trips = rows((result / "vehicleTrip.txt").read_text())
                self.assertEqual(sorted((int(r[2]), int(r[4])) for r in trips),
                                 list(zip(departures, expected)))

    def test_overlaps(self):
        # The later start wins even if it appears first. Ties use row order.
        limits = ("30000,60000,1,0,20", "0,120000,1,0,30", "20000,30000,0,1,45",
                  "30000,50000,2,0,25", "30000,40000,2,0,15", "50000,60000,2,0,35")
        self.run_case(limits, departures=(), checks=(
            "0,1,0,30", "20000,0,1,45", "29900,1,0,30", "30000,0,1,60",
            "30000,1,0,20", "59900,1,0,20", "60000,1,0,30", "120000,1,0,60",
            "30000,2,0,15", "40000,2,0,25", "50000,2,0,35", "60000,2,0,60"))

    def test_off_step(self):
        # Entry forecasts use exact ms. The first step at or after the
        # boundary sees the final effective limit, including a hidden expiry.
        limits = ("101,350,1,0,20", "301,505,1,0,30", "520,530,1,0,15")
        self.run_case(limits, departures=(), duration=1000, settings="SPEED_LIMIT_SECTION=55\n",
                      checks=("100,1,0,55", "101,1,0,20", "200,1,0,20", "300,1,0,20",
                              "400,1,0,30", "500,1,0,30", "505,1,0,55", "525,1,0,15",
                              "530,1,0,55", "600,1,0,55"))

    def test_legacy_and_full_day(self):
        limits = ("1,0,35", "100,300,1,0,25", "0,86400000,2,0,40")
        self.run_case(limits, departures=(), duration=1000, checks=(
            "0,1,0,35", "100,1,0,25", "300,1,0,35", "0,2,0,40",
            "86399900,2,0,40", "86399999,2,0,40", "86400000,2,0,60", "86400100,1,0,35"))

    def test_expiry_and_start_at_periodic_update(self):
        limits = ("0,120000,1,0,40", "120000,200000,2,0,30")
        result = self.run_case(limits, monitors=((1, 0),))
        detail, = rows((result / "inst/lnfd000001.txt").read_text())
        self.assertLess(int(detail[0]), 120000)
        summary, = rows((result / "inst/lnfs000001.txt").read_text())
        self.assertEqual(int(summary[0]), 120000)
        self.assertAlmostEqual(float(summary[1]) * 120 / 3600, DATA1_PASSENGER_FRACTION,
                               delta=1e-4)
        self.run_case(limits, departures=(), checks=(
            "119900,1,0,40", "119900,2,0,60", "120000,1,0,60", "120000,2,0,30"))

    def test_invalid_periods(self):
        for span in ("0,0", "500,499", "-1,100", "0,100ms", "0,4294967296"):
            with self.subTest(span=span):
                self.run_case(("# comment", "", f"{span},1,0,20"), departures=(),
                              duration=1000, error="speedLimit.txt:3: invalid speed limit interval")
        for speed in ("-1", "nan", "20kmh"):
            with self.subTest(speed=speed):
                self.run_case((f"1,0,{speed}",), departures=(), duration=1000,
                              error="speedLimit.txt:1: invalid speed limit (km/h)")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
