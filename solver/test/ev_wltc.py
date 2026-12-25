"""Replay the three Japanese WLTC phases with a separate SI energy calculation."""
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

DRIVER = Path(sys.argv.pop(1)).resolve()
TRACE = Path(__file__).with_name("wltc_kmh.txt").read_text(encoding="ascii")
SPEED = [float(v) for v in TRACE.split()]
FAMILY = "8-1,4.4,1.8,1.5,1780,3,-5,1,0.5,0,60,2.48,0.28,0.0129,0.87,8.193\n"
# A second EV with the optional body articulation column.
FAMILY += "8-2,4.4,1.8,1.5,1,1780,3,-5,1,0.5,0,60,2.48,0.28,0.0129,0.87,8.193\n"
# end time [s], peak [km/h], sum of 1 Hz speeds [0.1 km/h], 100 ms baseline [Wh/km]
PHASES = ((589, 56.5, 111403, 210.682), (1022, 76.6, 171212, 170.203),
          (1477, 97.4, 257822, 175.672))


def input_float(value):
    # VehicleTypeBuilder reads the type file with std::stof.
    return struct.unpack("f", struct.pack("f", value))[0]


AREA, CD, CRR, EFFICIENCY, GEAR = map(input_float, (2.48, 0.28, 0.0129, 0.87, 8.193))


def traction_j(speed, accel, seconds):
    # Flat lane, SI units, end-of-step speed. Independent of solver work helpers.
    rolling = 1780 * 9.80665 * CRR
    drag = 0.5 * 1.205 * CD * AREA * speed ** 2
    inertia = 1780 * (1.04 + 0.0025 * GEAR ** 2) * accel
    work = (rolling + drag + inertia) * speed * seconds
    if work >= 0:
        return work / EFFICIENCY
    return work * math.exp(-0.0411 / abs(accel))


class Replay(unittest.TestCase):
    def test_profile(self):
        self.assertEqual(len(SPEED), 1478)
        self.assertEqual(sum((t + 1) * round(v * 10) for t, v in enumerate(SPEED)), 487315165)
        start = 0
        for end, peak, total, _ in PHASES:
            phase = SPEED[start:end + 1]
            self.assertEqual((phase[0], phase[-1], max(phase)), (0, 0, peak))
            self.assertEqual(sum(round(v * 10) for v in phase), total)
            start = end

    def replay(self, ms, settings=None, watts=2000, other=2000, hvac=None, *,
               battery=None, usable=60, other_usable=60, basis=None, efficiency=1):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "vehicleFamily.txt").write_text(FAMILY)
            if settings is not None:
                (path / "evAuxiliary.txt").write_text(settings)
            if battery is not None:
                (path / "evBattery.txt").write_text(battery)
            command = [str(DRIVER), str(ms)]
            if basis is not None:
                command.extend([basis, str(efficiency)])
            subprocess.run(command, cwd=tmp, input=TRACE, text=True,
                           env=dict(os.environ, OMP_NUM_THREADS="1"), check=True, timeout=20)
            loads = (path / "loads.txt").read_text().split()
            self.assertEqual(list(map(float, loads)), [watts, other])
            components = (path / "components.txt").read_text().split()
            capacities = list(map(float, (path / "capacity.txt").read_text().split()))
            recharge = (path / "recharge.txt").read_text().split()
            lines = (path / "steps.txt").read_text().splitlines()

        per_second = 1000 // ms
        self.assertEqual(len(lines), 1477 * per_second)
        distance = auxiliary = net = phase_use = 0.0
        stopped_steps = 0
        self.assertEqual(capacities[:4], [kwh * 3600000 for kwh in (60, usable, 60, other_usable)])
        initial, initial_soc, final_soc = capacities[4:]
        self.assertAlmostEqual(initial, 0.8 * usable * 3600000, delta=1e-6)
        self.assertAlmostEqual(initial_soc, 0.8)
        phase = 0
        for step, line in enumerate(lines, 1):
            time, kmh, metres, aux, change, rejected, unmet, remaining = map(float, line.split())
            t, j = divmod(step - 1, per_second)
            dv = SPEED[t + 1] - SPEED[t]
            target = SPEED[t] + dv * (j + 1) / per_second
            seconds = ms / 1000
            distance += target / 3.6 * seconds
            use = traction_j(target / 3.6, dv / 3.6, seconds) + watts * seconds
            self.assertEqual(time, step * ms)
            self.assertAlmostEqual(kmh, target, delta=1e-7, msg=step)
            self.assertAlmostEqual(metres, distance, delta=1e-6, msg=step)
            self.assertAlmostEqual(aux, watts * seconds, delta=1e-6, msg=step)
            self.assertEqual((rejected, unmet), (0, 0), step)
            self.assertAlmostEqual(-change, use, delta=1e-5, msg=step)
            auxiliary += aux
            stopped_steps += abs(target) < 1e-8
            net += use
            self.assertAlmostEqual(remaining, initial - net, delta=0.001, msg=step)
            phase_use -= change
            end, _, total, expected = PHASES[phase]
            if time == end * 1000:
                if ms == 100 and watts == 2000:
                    self.assertAlmostEqual(phase_use / 3600 / (total / 36000), expected,
                                           delta=0.01, msg=end)
                phase_use = 0.0
                phase += 1

        self.assertEqual(phase, 3)
        self.assertAlmostEqual(final_soc, 0.8 - net / (usable * 3600000), delta=1e-10)
        if usable < 60:
            self.assertLess(final_soc, 0.8 - net / (60 * 3600000))
        self.assertAlmostEqual(metres, 15012.139, delta=0.01)
        self.assertAlmostEqual(auxiliary / 3600, watts * 1477 / 3600, delta=0.001)
        split, base_j, hvac_j, stopped_base, stopped_hvac = map(float, components)
        self.assertEqual(split, hvac is not None)
        hvac_w = hvac or 0
        self.assertAlmostEqual(base_j + hvac_j, auxiliary, delta=1e-5)
        self.assertAlmostEqual(hvac_j, hvac_w * 1477, delta=1e-5)
        stopped_s = stopped_steps * ms / 1000
        self.assertAlmostEqual(stopped_base, (watts - hvac_w) * stopped_s, delta=1e-5)
        self.assertAlmostEqual(stopped_hvac, hvac_w * stopped_s, delta=1e-5)

        # Recharging to the starting SoC must replace exactly the driving deficit.
        input_j, battery_j, loss_j, forecast, elapsed, restored = map(float, recharge)
        self.assertAlmostEqual(restored, initial, delta=1e-6)
        self.assertAlmostEqual(battery_j, net, delta=0.001)
        self.assertAlmostEqual(input_j, net / efficiency, delta=0.001)
        self.assertAlmostEqual(input_j, battery_j + loss_j, delta=1e-5)
        self.assertGreaterEqual(loss_j, 0)
        battery_w = 60000 * (efficiency if basis == "AC" else 1)
        self.assertAlmostEqual(forecast, net / battery_w, delta=1e-6)
        self.assertGreaterEqual(elapsed, forecast - 1e-8)
        self.assertLessEqual(elapsed, forecast + ms / 1000 + 1e-8)
        if ms == 100 and watts == 2000 and efficiency == 0.9:
            self.assertAlmostEqual(input_j / 3600 / (metres / 1000), 201.285, delta=0.01)
        return (initial - remaining) / 3600 / (metres / 1000)

    def test_compatibility(self):
        # The right-endpoint work integral depends on the step size.
        for ms, expected in ((100, 181.156), (200, 182.104)):
            with self.subTest(ms=ms):
                self.assertAlmostEqual(self.replay(ms), expected, delta=0.01)

    def test_usable_capacity(self):
        for ms in (100, 200):
            with self.subTest(ms=ms):
                baseline = self.replay(ms)
                reduced = self.replay(ms, battery="8-1, 54 # usable kWh\n", usable=54)
                self.assertAlmostEqual(reduced, baseline, delta=1e-8)
        self.replay(100, battery="8-2,49.5\n8-1,60\n", other_usable=49.5)

    def test_recharge_conversion(self):
        for ms, expected in ((100, 181.156), (200, 182.104)):
            for basis in ("AC", "BATTERY"):
                with self.subTest(ms=ms, basis=basis):
                    capacity = dict(battery="8-1,54\n", usable=54) if ms == 100 else {}
                    driving = self.replay(ms, basis=basis, efficiency=0.9, **capacity)
                    self.assertAlmostEqual(driving, expected, delta=0.01)

    def test_configured_loads(self):
        for ms in (100, 200):
            with self.subTest(ms=ms):
                low = self.replay(ms, "8-1, 200 # watts\n\ndefault, 600\n", 200, 600)
                off = self.replay(ms, "default,200\n8-1,0\n", 0, 200)
                self.assertAlmostEqual(low - off, 200 * 1477 / 54043.7, delta=1e-6)
                if ms == 100:
                    self.assertAlmostEqual(low, 131.963, delta=0.001)
        self.replay(100, "8-2,0\n", 2000, 0)
        self.replay(100, "default,0\n8-2,350.5\n", 0, 350.5)

    def test_split_loads(self):
        for ms in (100, 200):
            combined = self.replay(ms, "8-1,2000\n")
            split = self.replay(ms, "default,200,1800\n8-2,0\n", other=0, hvac=1800)
            self.assertEqual(combined, split)
        self.replay(100, "default,500\n8-1,200,0\n", 200, 500, hvac=0)
        self.replay(100, "8-1, 200, 800\ndefault,0,150\n", 1000, 150, hvac=800)
        self.replay(100, "default,200,800\n8-1,100\n", 100, 1000)

    def check_invalid(self, filename, content, diagnostic):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "vehicleFamily.txt").write_text(FAMILY)
            (path / filename).write_text(content)
            run = subprocess.run([str(DRIVER), "100"], cwd=tmp, input="0", text=True,
                                 stderr=subprocess.PIPE, timeout=10)
            self.assertEqual(run.returncode, 1)
            self.assertIn(diagnostic, run.stderr)

    def test_invalid_loads(self):
        for row in ("8-3,1", "2-1,1", "8-1x,1", "8-1,-1", "8-1,nan", "8-1,inf",
                    "8-1,1e999", "8-1,1W", "8-1,1 2", "8-1,", "8-1,2,", "default,1",
                    "8-1,100,-1", "8-1,0,nan", "8-1,1e308,1e308", "8-1,0,1,2",
                    "8-1,,200", "default,200,800", "8-1,200,800\n8-1,1000"):
            with self.subTest(row=row):
                self.check_invalid("evAuxiliary.txt", "# comment\ndefault,0\n" + row,
                                   f"evAuxiliary.txt:{len(row.splitlines()) + 2}:")

    def test_invalid_usable_capacity(self):
        for row in ("8-3,54", "2-1,54", "8-1x,54", "default,54", "8-1,0", "8-1,-1",
                    "8-1,nan", "8-1,inf", "8-1,1e999", "8-1,60.01", "8-1,54kWh",
                    "8-1,", "8-1,54,1", "8-1,54\n8-1,53"):
            with self.subTest(row=row):
                self.check_invalid("evBattery.txt", "# comment\n\n" + row,
                                   f"evBattery.txt:{len(row.splitlines()) + 2}:")

    def test_invalid_nominal_capacity(self):
        for value in ("0", "-1", "nan", "inf", "1e999", "1e308", "60kWh", "5 4", ""):
            with self.subTest(value=value):
                family = FAMILY.replace(",60,", f",{value},", 1)
                self.check_invalid("vehicleFamily.txt", family, "vehicleFamily.txt")


if __name__ == "__main__":
    unittest.main()
