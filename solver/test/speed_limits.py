"""Check speed-limit events and link observations on the Data1 network."""

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from traffic_counter import rows, simulate


class SpeedLimitCase(unittest.TestCase):
    def run_case(self, limits, *, departures=(1000,), duration=130000, monitors=(),
                 signals=False, checks=()):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        case = Path(tmp.name)
        (case / "speedLimit.txt").write_text("".join(line + "\n" for line in limits))
        (case / "linkFlowMonitor.txt").write_text(
            "".join(f"{i},{a},{b}\n" for i, (a, b) in enumerate(monitors, 1)))
        vehicles = "".join(f"{ms},1,3,20,0\n" for ms in departures)
        settings = f"FLAG_INPUT_SIGNAL={str(signals).lower()}\nINTERVAL_RENEW_LINK_FLOW=120\n"
        with patch.dict(os.environ, EMATES_TEST_SPEED_LIMITS=" ".join(checks)):
            proc = simulate(case, vehicles, "", "--no-cache-routing-read", "--no-cache-routing-write",
                            exe=EXE, duration=duration, settings=settings)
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
        self.assertAlmostEqual(float(summary[1]) * 140 / 3600, 1, delta=1e-4)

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
                self.assertLess(abs(volume - 1), 1e-4)
                self.assertAlmostEqual(float(a[0][1]), 3600000 / times[0], delta=1e-4)
                # Empty later windows report the limit of each incoming road.
                if len(times) > 1:
                    self.assertEqual(float(a[-1][3]), 20)
                    self.assertEqual(float(b[-1][3]), 40 if len(limits) == 2 else 60)
        self.assertEqual(summaries["two"], summaries["reversed"])


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
