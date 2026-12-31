"""Run with python3 solver/test/charging_timeline.py build/solver/charging-timeline-driver."""

import re
import sys
import unittest
from pathlib import Path

from routing_fixture import DIRECT, simulate


class ChargingTimelineTest(unittest.TestCase):
    def check_timeline(self, step_ms=200, leading=(1, 0.75), pause_ms=0, station="12,2,60",
                       compare_trips=False):
        deficits = (*leading, 0.25, 0.5, 0.75)
        options = dict(
            # Include the extra service for energy used on the approach.
            duration_ms=300000, ev_capacity_kwh=50, stations=(station,),
            vehicles=tuple(f"{1000 + 8000 * i},1,2,8-1,1,12" for i in range(len(deficits))),
            init=("FLAG_STRICT_ROUTING=true", "RECEIVE_WAITING_INFO_RATE=0",
                  "FLAG_OUTPUT_CS_INTERVAL=true", "FLAG_DELAYED_CS_WAIT_INFO=true",
                  f"CS_WAIT_DELIVERY_DELAY_MS={2 * step_ms}", "CS_WAIT_FALLBACK_SECONDS=55"),
            injection=" ".join(map(str, (step_ms, pause_ms, *deficits))),
        )
        # Place detectors 1 cm before entry and 1 cm after departure (#75).
        result = simulate(DRIVER, **options, counter_positions={(11, 12): -0.01, (12, 14): 0.01})
        if compare_trips:
            self.assertEqual(result.trip_bytes, simulate(DRIVER, **options).trip_bytes)
        entries = re.findall(r"CS_ENTRY (\d+) (\d+) (\S+) (\S+)", result.log)
        # A row per station, including idle steps, never one per port.
        series = result.cs_intervals
        self.assertTrue(series)
        self.assertTrue(all(r["cs_id"] == "000012" and int(r["interval_ms"]) == step_ms
                            and int(r["end_ms"]) == step * step_ms
                            for step, r in enumerate(series, 1)))
        self.assertEqual(series[0]["report_status"], "pending")
        self.assertEqual(series[0]["estimated_wait_s"], "0")
        self.assertEqual(series[0]["reported_wait_s"], "")
        for i, (_, observed_ms, wait, _) in enumerate(entries):
            index = int(observed_ms) // step_ms - 1
            row = series[index]
            self.assertEqual(tuple(int(row[k]) for k in ("waiting", "charging", "on_site")),
                             (max(i - 1, 0), min(i + 1, 2), i + 1))
            self.assertAlmostEqual(float(row["estimated_wait_s"]), float(wait))
            report = series[index + 2]
            self.assertEqual(report["report_status"], "delivered")
            self.assertEqual(report["observation_ms"], observed_ms)
            self.assertEqual(report["delivery_ms"], report["end_ms"])
            self.assertEqual(report["reported_wait_s"], row["estimated_wait_s"])
        ids = [f"{i:06d}" for i in range(len(deficits))]
        self.assertEqual([row[0] for row in entries], ids, result.log)
        trips = [line.split(",") for line in result.trip_bytes.decode().splitlines()
                 if line and not line.startswith("#")]
        self.assertCountEqual([row[0] for row in trips], ids)
        by_id = {row[0]: row for row in trips}

        # Replay the actual releases in FIFO order independently of the forecast.
        releases = [0, 0]
        for i, (vehicle, observed_ms, wait, service) in enumerate(entries):
            row = by_id[vehicle]
            self.assertEqual(len(row), 19, row)
            self.assertEqual(row[16], "000012")
            entry, start, end = map(int, row[5:8])
            # Neither the wait nor charging may repeat the approach crossing.
            passages = [p for p in result.passages if p.vehicle == vehicle]
            self.assertEqual([(p.start, p.end) for p in passages], list(zip(DIRECT, DIRECT[1:])))
            self.assertLessEqual(passages[2].time_ms, entry)
            self.assertGreaterEqual(passages[3].time_ms, end)
            self.assertEqual(entry, int(observed_ms))
            self.assertEqual(start, max(entry, min(releases)), row)
            self.assertGreater(end, start)
            self.assertEqual(int(row[4]) - int(row[8]), end - entry)
            releases[releases.index(min(releases))] = end
            self.assertEqual(list(map(int, row[10:13])), [start - entry, end - start, end - entry])

            # All five enter before the optional outage. It extends service
            # for the first two EVs and waiting for the three queued EVs.
            immediate = i < 2
            wait_ms = start - entry - (0 if immediate else pause_ms)
            service_ms = end - start - (pause_ms if immediate else 0)
            self.assertGreaterEqual(wait_ms, 0)
            self.assertEqual(wait_ms == 0, immediate)
            self.assertEqual(float(wait) == 0, immediate)
            # At 60 kW each kWh takes 60 s, plus energy used on the approach.
            self.assertAlmostEqual(float(service), 60 * deficits[i], delta=10)
            # A port change takes up to one step, and delivery rounds up
            # to a whole step. The published wait predates this step's actions.
            self.assertAlmostEqual(service_ms, 1000 * float(service), delta=2 * step_ms)
            self.assertAlmostEqual(wait_ms, 1000 * float(wait),
                                   delta=(1 + 2 * max(0, i - 2)) * step_ms)
            print(f"step_ms={step_ms} pause_ms={pause_ms} leading_kWh={leading} EV={vehicle} "
                  f"entry_ms={entry} start_ms={start} end_ms={end} "
                  f"wait_s={wait} service_s={service} "
                  f"wait_error_ms={wait_ms - 1000 * float(wait):.3f} "
                  f"service_error_ms={service_ms - 1000 * float(service):.3f}")

    def test_admission_and_delivery(self):
        self.check_timeline(compare_trips=True)

    def test_ac_port_wait_and_delivery(self):
        # 75 kW AC at 80% must give the same 60 kW service and FIFO forecasts.
        self.check_timeline(station="12,2,75,AUTO,0,0,AC,0.8")

    def test_finer_step(self):
        self.check_timeline(step_ms=100)

    def test_reversed_port_order(self):
        self.check_timeline(leading=(0.75, 1))

    def test_interrupted_delivery(self):
        self.check_timeline(pause_ms=5000)

    def test_station_energy(self):
        # Two connected EVs at 5, 3 and 0 kW, followed by the last 100 and
        # 600 J to target. Compare measured battery gains and both CS counters.
        for node, suffix, efficiency, threads in ((2, "", 1, 1), (12, ",AUTO,0,0,AC,0.8", .8, 2)):
            with self.subTest(node=node):
                result = simulate(
                    DRIVER, duration_ms=110000, ev_capacity_kwh=50, threads=threads,
                    stations=(f"{node},2,5{suffix}",),
                    vehicles=("1000,1,2,8-1,1,12", "9000,1,2,8-1,1,12"),
                    init=("FLAG_STRICT_ROUTING=true", "RECEIVE_WAITING_INFO_RATE=0",
                          "FLAG_OUTPUT_CS_INTERVAL=true"),
                    injection=f"100 0 1 1 1 1 1 {node:06d}",
                )
                rows = re.findall(r"CS_ENERGY (\S+) (\S+) (\S+) (\d+)", result.log)
                full = 500 * efficiency
                gains = [0, 2 * full, 600 * efficiency, 0, 100 + full, 600 - full, 0]
                self.assertEqual(len(rows), len(gains), result.log)
                expected_total = 0
                series = result.cs_intervals
                start = next(i for i, r in enumerate(series) if r["on_site"] == "2") + 1
                for i, (row, gain, connected) in enumerate(zip(rows, gains, [2, 2, 2, 2, 1, 0, 0])):
                    interval = series[start + i]
                    self.assertEqual(int(interval["charging"]), connected)
                    self.assertEqual(interval["waiting"], "0")
                    self.assertAlmostEqual(float(interval["battery_energy_kwh"]) * 3600000,
                                           gain, delta=1e-6)
                    self.assertAlmostEqual(float(interval["battery_power_kw"]) * 100,
                                           gain, delta=1e-6)
                    if node == 12 and i in (0, 3):  # No power is available.
                        self.assertEqual(interval["estimated_wait_s"], "")
                    expected_total += gain
                    self.assertEqual(int(row[3]), connected)
                    for actual, expected in zip(row, (gain, gain, expected_total)):
                        self.assertAlmostEqual(float(actual), expected, delta=1e-6)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
