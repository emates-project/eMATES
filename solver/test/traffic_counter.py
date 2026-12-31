"""Run with python3 solver/test/traffic_counter.py build/solver/advmates-calc."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


DATA = Path(__file__).resolve().parents[2] / "examples" / "Data1"
# Data1, 1 -> 0: 150 m between nodes, 2 m at the origin, then half of
# five lanes plus the shoulder and the intersection margin at node 0.
DATA1_APPROACH_M = 150 - 2 - (5 * 3.5 / 2 + 1 + 2)
# Integrating link flow over time gives vehicle-distance / section length.
# A passenger car enters with its center half a body length inside the link.
DATA1_PASSENGER_FRACTION = (DATA1_APPROACH_M - 4.4 / 2) / DATA1_APPROACH_M
NO_DETAIL = "--no-output-monitor-d"
NO_SUMMARY = "--no-output-monitor-s"


def simulate(case, vehicles, counters, *options, exe=None, duration=100000, settings="",
             driver_args=()):
    for name in ("network.txt", "mapPosition.txt"):
        shutil.copy(DATA / name, case)
    shutil.copytree(DATA / "signals", case / "signals")
    (case / "init.txt").write_text("NUM_THREAD=1\n" + settings)
    (case / "fixedGenerateTable.txt").write_text(vehicles)
    (case / "trafficCounter.txt").write_text(counters)
    return subprocess.run(
        [exe or EXE, *driver_args, "-d", str(case) + "/", "-r", "1", "-t", str(duration), "-s", "-L",
         "--no-generate-random-vehicle", *options],
        env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60,
    )


def run(vehicles, interval, *options, exe=None, invalid=False, duration=100000):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        process = simulate(case, vehicles, f"# detector\n\n1,1,0,50,{interval}\n",
                           *options, exe=exe, duration=duration)
        if invalid:
            return process
        process.check_returncode()
        result = case / "result"
        detail = result / "inst" / "trcd000001.txt"
        summary = result / "inst" / "trcs000001.txt"
        return (detail.read_text(), summary.read_text(),
                (result / "vehicleTrip.txt").read_bytes())


def rows(text):
    return [line.split(",") for line in text.splitlines() if not line.startswith("#")]


class TrafficCounterTest(unittest.TestCase):
    def test_monitor_options(self):
        groups = (("trcd", "lnfd", "iflw"), ("trcs", "lnfs", "cnvy"))
        flags = ("TRAFFIC_COUNTER_D", "TRAFFIC_COUNTER_S", "LINK_FLOW_MONITOR_D",
                 "LINK_FLOW_MONITOR_S", "INFLOW_MONITOR", "CONVOY_MONITOR")
        disabled = "".join(f"FLAG_OUTPUT_{key}=false\n" for key in flags)
        baseline = {}
        for settings, options, details, summaries in (
                ("", (), True, True),
                ("", ("-m",), False, False),
                ("", (NO_DETAIL,), False, True),
                ("", (NO_SUMMARY,), True, False),
                (disabled, (), False, False),
                (disabled, ("-M",), True, True),
                (disabled, ("--output-monitor", NO_SUMMARY), True, False),
                ("", ("--no-output-monitor", "--output-monitor-s"), False, True),
                ("", ("-m", "--output-monitor-d"), True, False)):
            with self.subTest(options=options, settings=settings), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                (case / "linkFlowMonitor.txt").write_text("1,1,0\n")
                (case / "inflowMonitor.txt").write_text("1,1\n")
                (case / "convoyMonitor.txt").write_text("1,1,0\n")
                proc = simulate(case, "1000,1,3,20,0\n", "1,1,0,50,30000\n", *options,
                                settings=settings + "FLAG_OUTPUT_RUN_INFO=false\n", duration=300000)
                self.assertEqual(proc.returncode, 0, proc.stdout[-1000:])
                result = case / "result"
                trip = (result / "vehicleTrip.txt").read_bytes()
                self.assertEqual(trip, baseline.setdefault("trip", trip))
                for group, enabled, counts in zip(groups, (details, summaries), ((1, 1, 1), (10, 2, 10))):
                    for key, expected in zip(group, counts):
                        records = rows((result / "inst" / f"{key}000001.txt").read_text())
                        self.assertEqual(len(records), expected if enabled else 0, key)
                        if enabled:
                            self.assertEqual(records, baseline.setdefault(key, records), key)

    def test_link_output_switch(self):
        if HALF_STEP is None:
            self.skipTest("requires counter-step-driver")
        # Re-enable detail after two passages and summaries after one full interval.
        vehicles = "".join(f"{ms},1,3,20,0\n" for ms in (1000, 20000, 70000))
        runs = []
        for switch in ("", "--switch-link-detail", "--switch-link-summary"):
            with tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                (case / "linkFlowMonitor.txt").write_text("1,1,0\n")
                proc = simulate(case, vehicles, "", "-m" if switch else "-M",
                                exe=HALF_STEP if switch else EXE, duration=300000,
                                driver_args=(switch,) if switch else (),
                                settings="FLAG_INPUT_SIGNAL=false\nFLAG_OUTPUT_RUN_INFO=false\n")
                self.assertEqual(proc.returncode, 0, proc.stdout[-1000:])
                out = case / "result/inst"
                runs.append([rows((out / f"lnf{suffix}000001.txt").read_text())
                             for suffix in ("d", "s")])
        detail, summary = runs[0]
        self.assertEqual([int(r[0]) for r in detail], [13900, 32900, 82900])
        self.assertEqual([int(r[0]) for r in summary], [120000, 240000])
        self.assertEqual(runs[1], [detail[2:], []])
        self.assertEqual(runs[2], [[], summary[1:]])

    def test_cross_lane_end(self):
        # The last three positions lie in the last movement step on 1 -> 0.
        # The reverse direction is never traversed.
        for kind in ("2-1", "8-1"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                (case / "vehicleFamily.txt").write_text(
                    "2-1,4.4,1.83,1.315,0,3,-5,1,0.5,0\n"
                    "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n")
                (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
                (case / "csList.txt").write_text("")
                counters = ("1,1,0,-10,1000\n2,1,0,-0.5,1000\n3,1,0,-0.1,1000\n"
                            "4,1,0,-0.01,1000\n5,0,1,-0.01,1000\n")
                def observe(folder, sites):
                    proc = simulate(folder, f"1000,1,3,{kind},0\n", sites, "--gen-ev",
                                    "--no-cache-routing-read", "--no-cache-routing-write",
                                    duration=30000, settings="RECEIVE_WAITING_INFO_RATE=0\n")
                    self.assertEqual(proc.returncode, 0, proc.stdout[-1000:])
                    trip, = rows((folder / "result/vehicleTrip.txt").read_text())
                    return trip

                # With the same rerouting clocks, both classes take the same path.
                # Keep a detector-free run to check that the monitors are passive.
                control = case / "control"
                control.mkdir()
                for name in ("vehicleFamily.txt", "vehicleRoutingParam.txt", "csList.txt"):
                    shutil.copyfile(case / name, control / name)
                trip = observe(case, counters)
                self.assertEqual(trip, observe(control, ""))
                result = case / "result"
                self.assertEqual(int(trip[3]), 24000)
                self.assertAlmostEqual(float(trip[15 if kind == "8-1" else 7]), 293.802, places=3)
                for i in range(1, 6):
                    with self.subTest(counter=i):
                        detail = rows((result / "inst" / f"trcd{i:06d}.txt").read_text())
                        summary = rows((result / "inst" / f"trcs{i:06d}.txt").read_text())
                        expected = [(trip[0], kind)] if i != 5 else []
                        self.assertEqual([(p[2], p[3]) for p in detail], expected)
                        if expected:
                            self.assertEqual(int(detail[0][0]), 13300 if i == 1 else 13900)
                        self.assertEqual(sum(int(row[6]) for row in summary), len(expected))
                        self.assertEqual(int(summary[-1][3]), len(expected))

    def test_invalid_distance(self):
        # Numeric syntax is checked even without counter output.
        for value in ("abc", "50m", "5 0", "nan", "+inf", "-infinity", "1e400", ""):
            options = (NO_DETAIL, NO_SUMMARY) if value == "nan" else ()
            with self.subTest(value=value), tempfile.TemporaryDirectory() as tmp:
                case = Path(tmp)
                counters = f"1,1,0,20,1000\n# another counter\n\n7,1,0,{value},1000\n"
                proc = simulate(case, "1000,1,3,20,0\n", counters, *options, duration=1000)
                self.assertEqual(proc.returncode, 1, proc.stdout[-1000:])
                self.assertIn(f"trafficCounter.txt:4: traffic counter ID=000007 "
                              f"distance_m={value} ", proc.stdout)
                self.assertNotRegex(proc.stdout, r"(?m)^Time:")
                self.assertFalse(list((case / "result/inst").glob("trc*.txt")))

    def test_signed_distance_and_section_bounds(self):
        # Endpoints are valid inputs, independently of crossing detection there.
        length = DATA1_APPROACH_M
        offsets = (" +5e1 ", 0, length, -length, length + 0.01, -length - 0.01)
        counters = "".join(f"{i},1,0,{offset},1000\n"
                           for i, offset in enumerate(offsets, 1))
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            proc = simulate(case, "1000,1,3,20,0\n", counters, duration=30000)
            self.assertEqual(proc.returncode, 0, proc.stdout[-1000:])
            inst = case / "result/inst"
            for i in range(1, 7):
                self.assertEqual((inst / f"trcd{i:06d}.txt").exists(), i <= 4)
            self.assertEqual(proc.stdout.count("is too large for section"), 2)
            positive = rows((inst / "trcd000001.txt").read_text())
            self.assertEqual(len(positive), 1)
        # Measure the same position from downstream, in a separate run
        # because two detectors must not share a site.
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            proc = simulate(case, "1000,1,3,20,0\n", f"1,1,0,{50 - length},1000\n",
                            duration=30000)
            self.assertEqual(proc.returncode, 0, proc.stdout[-1000:])
            negative = rows((case / "result/inst/trcd000001.txt").read_text())
            self.assertEqual(negative, positive)

    def test_invalid_interval(self):
        for value in ("0", "25050", "-100", "", "100.0", "100ms", "4294967300"):
            for flags in ((), (NO_DETAIL, NO_SUMMARY)):
                with self.subTest(value=value, flags=flags):
                    proc = run("", value, *flags, invalid=True, duration=1000)
                    self.assertEqual(proc.returncode, 1, proc.stdout[-1000:])
                    self.assertIn(f"trafficCounter.txt:3: traffic counter ID=000001 "
                                  f"interval_ms={value} ", proc.stdout)
                    self.assertIn("step_ms=100", proc.stdout)
                    self.assertNotRegex(proc.stdout, r"(?m)^Time:")

    def test_actual_step(self):
        for exe, interval in ((EXE, 30000), (HALF_STEP, 25050)):
            if exe is None:
                continue  # Direct invocation without the optional 50 ms driver.
            with self.subTest(interval=interval):
                detail, summary, _ = run("1000,1,3,20,0\n", interval, exe=exe, duration=60000)
                self.assertEqual(len(rows(detail)), 1)
                self.assertEqual([int(row[1]) for row in rows(summary)], [interval, 2 * interval])
                self.assertEqual([int(row[6]) for row in rows(summary)], [1, 0])

    def test_lanes_and_classes(self):
        vehicles = "".join(f"{ms},1,3,{kind},0\n"
                           for ms in (1000, 6000, 12000) for kind in (20, 50))
        detail, summary, trips = run(vehicles, 10000)
        lanes = re.findall(r"lane\[(\d+)\]", summary)
        passages = rows(detail)
        self.assertEqual(len(lanes), 2)
        self.assertEqual({p[1] for p in passages}, set(lanes))
        self.assertEqual(len({p[2] for p in passages}), 6)
        self.assertEqual(len(passages), 6)
        self.assertEqual(len(rows(summary)), 10)
        for row in rows(summary):
            begin, end = map(int, row[:2])
            window = [p for p in passages if begin < int(p[0]) <= end]
            expected = [sum(p[1] == lane and p[3] == kind for p in window)
                        for lane in lanes for kind in ("2-0", "5-0")]
            self.assertEqual(list(map(int, row[8:])), expected)
            self.assertEqual(list(map(int, row[6:8])),
                             [sum(expected[::2]), sum(expected[1::2])])
        self.assertEqual(list(map(int, rows(summary)[-1][3:6])), [6, 3, 3])

        for flags in [(NO_DETAIL,), (NO_SUMMARY,), (NO_DETAIL, NO_SUMMARY)]:
            with self.subTest(flags=flags):
                d, s, t = run(vehicles, 10000, *flags)
                self.assertEqual(t, trips)
                self.assertEqual(rows(d), [] if NO_DETAIL in flags else passages)
                self.assertEqual(rows(s), [] if NO_SUMMARY in flags else rows(summary))

    def test_interval_boundary(self):
        # The car passes at 7700 ms. The closing step belongs to the current bin.
        vehicle = "1000,1,3,20,0\n"
        for interval, first_bin in [(7600, 1), (7700, 0), (7800, 0)]:
            with self.subTest(interval=interval):
                detail, summary, trips = run(vehicle, interval)
                self.assertEqual([int(p[0]) for p in rows(detail)], [7700])
                counts = rows(summary)
                self.assertEqual(len(counts), 100000 // interval)
                for i, row in enumerate(counts):
                    self.assertEqual(int(row[3]), int(i >= first_bin))
                    self.assertEqual(int(row[6]), int(i == first_bin))
                _, summary_only, other_trips = run(vehicle, interval, NO_DETAIL)
                self.assertEqual(summary_only, summary)
                self.assertEqual(other_trips, trips)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    HALF_STEP = (Path(sys.argv.pop(1)).resolve()
                 if len(sys.argv) > 1 and Path(sys.argv[1]).is_file() else None)
    unittest.main()
