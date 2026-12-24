"""Check that a selected charging detour is driven, including the return leg."""
import csv
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from routing_fixture import rows
from station_flow import prepare_station


SECTIONS = ((3, 16), (16, 19), (19, 16), (16, 3), (3, 4))


class StationDetourTest(unittest.TestCase):
    def run_trip(self, rate, strategy="RANDOM", deny_return=False):
        with tempfile.TemporaryDirectory() as tmp:
            case = Path(tmp)
            prepare_station(case, 1200, deadend=True)
            (case / "init.txt").write_text(
                "NUM_THREAD=1\nINTERVAL_RENEW_LINK_FLOW=30\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n"
                f"RECEIVE_WAITING_INFO_RATE={rate}\nCS_SEARCH_STRATEGY_ORDINAL={strategy}\n"
                f"CS_SEARCH_STRATEGY_RECV_INFO={strategy}\n")
            # Station 19 is optional. The driver checks mandatory gates throughout.
            (case / "fixedGenerateTable.txt").write_text("1000,0,4,8-1,0\n")
            (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
            (case / "trafficCounter.txt").write_text("".join(
                f"{i},{a},{b},10,5000\n" for i, (a, b) in enumerate(SECTIONS, 1)))
            if deny_return:
                (case / "trafficControlSection.txt").write_text("19,16,-,8-1\n")
            proc = subprocess.run(
                [DRIVER, "-d", tmp + "/", "-r", "107", "-t", "420100", "-s", "-L",
                 "--output-monitor-d", "--gen-ev", "--no-generate-random-vehicle",
                 "--no-cache-routing-read", "--no-cache-routing-write"],
                env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case, timeout=60,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            log = proc.stdout
            self.assertEqual(proc.returncode, 0, log[-2000:])
            self.assertIn("FLOW_TOPOLOGY 1", log)
            result = case / "result"
            with (result / "routeObservations.csv").open(newline="") as stream:
                obs, = csv.DictReader(stream)
            self.assertEqual(obs["status"], "exited", obs)
            self.assertEqual(obs["requested_origin"], "000000")
            self.assertEqual(obs["requested_waypoints"], "")
            for key in ("requested_goal", "final_goal", "actual_exit"):
                self.assertEqual(obs[key], "000004", obs)
            for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                self.assertEqual(obs[key], "0", obs)
            trip, = rows(result / "vehicleTrip.txt")
            self.assertEqual(len(trip), 19)
            self.assertEqual(trip[:2], [obs["vehicle_id"], "8-1"])
            self.assertEqual(trip[3], obs["recorded_ms"])
            self.assertEqual(trip[13:15], ["000000", "000004"])
            self.assertEqual(int(trip[18]), rate)

            choices = re.findall(rf"selected CS Veh: {trip[0]} CS: (\S+) Cost:", log)
            self.assertTrue(choices, log[-2000:])
            if strategy == "COST":
                # Free choice must follow the scores even if the penalty model changes.
                scores = re.findall(rf"search CS veh {trip[0]} CS (\d+) cost (\S+)", log)
                self.assertCountEqual([node for node, _ in scores], ["000019", "000004"])
                costs = {node: float(value) for node, value in scores}
                self.assertEqual(choices, [min(costs, key=costs.get)])
                detour = choices[0] == "000019"
            elif deny_return:
                self.assertEqual(set(choices), {"nullpt"})
                detour = False
            else:
                # RANDOM considers just the single station, excluding the direct trip.
                self.assertEqual(set(choices), {"000019"})
                if rate:
                    self.assertGreater(len(choices), 1, "expected reselection of station 19")
                else:
                    self.assertEqual(len(choices), 1)
                detour = True

            self.assertEqual(re.findall(r"^FLOW_SERVED (\d+)$", log, re.M), [str(int(detour))])
            admissions = re.findall(rf"entered CS Veh: {trip[0]} CS: (\d+) time_ms: (\d+)", log)
            self.assertEqual(admissions, [("000019", trip[5])] if detour else [])
            times = []
            for i, section in enumerate(SECTIONS, 1):
                samples = list(rows(result / "inst" / f"trcd{i:06d}.txt"))
                self.assertEqual(len(samples), int(detour or section == (3, 4)), section)
                for sample in samples:
                    self.assertEqual(sample[2], trip[0])
                    times.append(int(sample[0]))
            self.assertEqual(times, sorted(times))
            self.assertLessEqual(times[-1], int(trip[3]))
            if detour:
                self.assertEqual(trip[16], "000019")
                entry, start, restart = map(int, trip[5:8])
                self.assertLessEqual(times[1], entry)
                self.assertLessEqual(entry, start)
                self.assertLess(start, restart)
                self.assertLessEqual(restart, times[2])
                self.assertEqual(int(trip[11]), restart - start)
            else:
                self.assertEqual(trip[16], "")
                self.assertEqual(trip[5:8], ["0", "0", "0"])

    def test_pinned_station_and_reselection(self):
        for rate in (0, 1):
            with self.subTest(rate=rate):
                self.run_trip(rate)

    def test_free_choice(self):
        self.run_trip(0, strategy="COST")

    def test_denied_return_preserves_direct_trip(self):
        self.run_trip(0, deny_return=True)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
