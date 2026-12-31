"""Check approach and turning observations before, during and after a CS visit."""
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from fast_charging import DATA


def prepare_station(case, power, deadend=False):
    shutil.copytree(DATA / "signals", case / "signals")
    network = {10: "10,21,19", 16: "16,212121,19,18,3", 19: "19,1111,16,10"}
    positions = {10: "10,100,-300,0", 19: "19,100,-200,0"}
    if not deadend:
        network.update({10: "10,21,20", 19: "19,1111,16,20", 20: "20,1111,19,10"})
        positions.update({10: "10,100,-400,0", 20: "20,100,-300,0"})
    for name, changes in (("network.txt", network), ("mapPosition.txt", positions)):
        rows = {int(r.split(",")[0]): r for r in (DATA / name).read_text().splitlines()
                if r.strip()}
        rows.update(changes)
        (case / name).write_text("\n".join(rows.values()) + "\n")
    name = "unsignalizedIntersection.txt"
    (case / name).write_text((DATA / name).read_text().rstrip() + "\n19\n"
                             + ("" if deadend else "20\n"))
    (case / "init.txt").write_text(
        "NUM_THREAD=1\nINTERVAL_RENEW_LINK_FLOW=30\nRECEIVE_WAITING_INFO_RATE=0\n"
        "CS_SEARCH_STRATEGY_ORDINAL=COST\n")
    (case / "csList.txt").write_text(f"19,1,{power}\n" if power else "")
    (case / "vehicleFamily.txt").write_text(
        "2-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0\n"
        "8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8\n")


def simulate(power, deadend=False, queued=False, terminal=False, bounded=False):
    with tempfile.TemporaryDirectory() as tmp:
        case = Path(tmp)
        prepare_station(case, power, deadend)
        with (case / "init.txt").open("a") as settings:
            settings.write(f"RESULT_RUN_INFO_FILE={os.devnull}\n")
        trip = "0,4,8-1,0" if deadend else ("0,10,8-1,0" if power else "0,10,2-1,0")
        if deadend:
            # A mandatory waypoint alone is not a service request. Select the
            # only station explicitly so its turnaround is a charging visit.
            config = case / "init.txt"
            config.write_text(config.read_text().replace("ORDINAL=COST", "ORDINAL=RANDOM"))
        if bounded:
            (case / "csList.txt").write_text(f"19,1,{power},AUTO,0,0,BATTERY,1,0\n")
            with (case / "init.txt").open("a") as config:
                config.write("EV_CHARGING_TRIGGER_SOC=0.8\nFLAG_OUTPUT_ROUTE_OBSERVATIONS=true\n")
        if terminal:
            trip = "0,19,8-1,0"
            with (case / "init.txt").open("a") as stream:
                stream.write("FLAG_STRICT_ROUTING=true\n")
        (case / "fixedGenerateTable.txt").write_text(
            "".join(f"{t},{trip}\n" for t in ((1000, 21000) if queued or bounded else (1000,))))
        (case / "vehicleRoutingParam.txt").write_text("1,0,0,0,0,0,0\n")
        proc = subprocess.run(
            [DRIVER, "-d", tmp + "/", "-r", "107", "-t", "420100", "-s", "-m", "-L",
             "--no-generate-random-vehicle", "--gen-ev",
             "--no-cache-routing-read", "--no-cache-routing-write"],
            env=dict(os.environ, OMP_NUM_THREADS="1"), cwd=case,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60)
        if proc.returncode:
            raise RuntimeError(proc.stdout[-1800:])
        if bounded:
            events = (case / "result/routeEvents.csv").read_text().splitlines()[1:]
            if [line.split(",")[-1] for line in events] != ["full", "direct"]:
                raise AssertionError(events)
        if queued and not all("FLOW_IDLE " + phase in proc.stdout
                              for phase in ("waiting", "charging")):
            raise AssertionError("Missing a periodic tick during queueing or service")
        rows = (case / "result/vehicleTrip.txt").read_text().splitlines()
        times = [tuple(map(float, line.split())) for line in re.findall(r"^FLOW_TIME (.*)", proc.stdout, re.M)]
        counts = [tuple(map(int, line.split())) for line in re.findall(r"^FLOW_COUNT (.*)", proc.stdout, re.M)]
        topology = int(re.search(r"FLOW_TOPOLOGY (-?\d+)", proc.stdout)[1])
        return topology, times, counts, [row.split(",") for row in rows]


class StationFlowTest(unittest.TestCase):
    def test_through_control(self):
        topology, times, counts, trips = simulate(None)
        self.assertEqual(topology, -1)
        self.assertEqual(tuple(map(sum, zip(*counts))), (0, 1))
        self.assertEqual(len(trips), 1)
        self.assertTrue(any(v > 0 for _, _, v in times))

    def test_charge_at_destination(self):
        topology, _, counts, trips = simulate(1200, terminal=True)
        self.assertEqual(topology, 0)
        self.assertEqual(counts, [(0, 0)] * len(counts))
        trip, = trips
        self.assertEqual(trip[13:15], ["000000", "000019"])
        self.assertEqual(trip[16], "000019")
        self.assertGreater(int(trip[11]), 0)
        self.assertLessEqual(int(trip[7]), int(trip[3]))

    def test_refused_turnaround(self):
        # RANDOM normally samples stations only. Refusal must also allow
        # a feasible direct trip back along the dead-end approach.
        topology, _, _, trips = simulate(600, deadend=True, bounded=True)
        self.assertEqual(topology, 1)
        self.assertEqual(sorted(row[16] for row in trips), ["", "000019"])
        self.assertTrue(all(row[14] == "000004" and row[3] != "******" for row in trips))

    def test_visits(self):
        for deadend in (False, True):
            with self.subTest(deadend=deadend):
                observed = []
                for power, queued in ((600, False), (1200, False), (1200, True)):
                    topology, times, counts, trips = simulate(power, deadend, queued)
                    self.assertEqual(topology, int(deadend))
                    self.assertEqual(len(times), 14)
                    self.assertEqual(counts, [(0, 0)] * len(times))
                    self.assertTrue(all(math.isfinite(t) and t > 0 and t == u for t, u, _ in times))
                    self.assertTrue(any(v > 0 for _, _, v in times))
                    self.assertEqual(len(trips), 2 if queued else 1)
                    self.assertTrue(all(len(row) == 19 and row[16] == "000019" for row in trips), trips)
                    self.assertEqual(any(int(row[10]) > 0 for row in trips), queued)
                    for row in trips:
                        entry, start, exit_ms = map(int, row[5:8])
                        self.assertEqual(list(map(int, row[13:15])), [0, 4 if deadend else 10])
                        self.assertLess(exit_ms, int(row[3]))
                        self.assertLess(entry // 30000, exit_ms // 30000)
                        self.assertEqual(start - entry, int(row[10]))
                        self.assertEqual(exit_ms - start, int(row[11]))
                        self.assertEqual(int(row[4]) - int(row[8]), exit_ms - entry)
                    if not queued:
                        observed.append((times, int(trips[0][12])))
                self.assertEqual(observed[0][0], observed[1][0])
                self.assertGreater(observed[0][1], observed[1][1])


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
