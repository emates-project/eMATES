"""Verify right-turn conflicts and stop-line crossings on a four-arm junction."""
import csv
from itertools import combinations, groupby
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from traffic_integrity import check_motion, overlap


GREEN, RED, YELLOW = "1 0", "2 0", "3 0"
THROUGH, RIGHT = "2 1", "2 3"
TURN_IN, STRAIGHT_IN = "000000000001", "000000000003"
JUNCTION = "000000"


def simulate(phases, *, offset=400, turn=True, speed=50, span=150, gap=None, splits_at=(),
             settings=(), crossing=None, seed=1, goal=1, turn_goal=2, lead=0, upstream=GREEN,
             exit_limit=None, yellow_pair_ms=None, storage=None, walk_at=None,
             follow_ms=None, feeder=False, sleeping=None, blocked=False, skew=False,
             narrow=False, turn_gap=None, turn_start=(6.5, 5.4), diagnostics=None,
             stops=None, turning_queue=None, occupied_feeder=False, stopped_through=False):
    """Default right turn vs through, or a truck clearing before another green."""
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp)

        def write(name, *lines):
            (p / name).write_text("\n".join(lines) + "\n")

        # 直進側の道路を青信号の二枝交差点で分割する。単位は原点からの距離 [m]。
        # Split the straight approach at green two-arm nodes, at offsets [m] from 0.
        chain = [0, *range(5, 5 + len(splits_at)), 3]
        # storage = (downstream signal distance [m], request interval [ms], red end [ms])
        via = 5 + len(splits_at)
        node = via if storage else 1
        write("network.txt", f"0,11111111,{node},2,{chain[1]},4",
              f"1,11,{via if storage else 0}", "2,11,0",
              *([f"{via},1111,0,1"] if storage else []),
              f"3,11,{chain[-2]}", "4,11,0",
              *(f"{node},1111,{prev},{nxt}" for prev, node, nxt in
                zip(chain, chain[1:], chain[2:])))
        distance = storage[0] if storage else 0
        write("mapPosition.txt", "0,0,0,0", f"1,{-span-distance},0,0", f"2,0,{-span},0",
              *([f"{via},{-distance},0,0"] if storage else []),
              f"3,{span},0,0", f"4,0,{span},0",
              *(f"{node},{x},0,0" for node, x in zip(chain[1:], splits_at)))
        if skew or turn_gap is not None:
            # 鋭角の交錯域を通る二車線の直進車と対向右折車。
            # A moving right turn across two through lanes at an oblique angle.
            write("network.txt", "0,22222222,1,2,3,4",
                  *(f"{n},22,0" for n in range(1, 5)))
            write("mapPosition.txt", "0,0,0,0", "1,-450,0,0", "2,0,-450,0",
                  "3,450,-160,0", "4,-100,450,0")
            if turn_gap is not None:
                write("mapPosition.txt", "0,0,0,0", "1,-400,200,0", "2,-200,-400,0",
                      "3,400,-400,0", "4,0,450,0")
            if narrow:
                # 主道路2車線、交差道路1車線。短い直交交錯域。
                # Two through lanes and a narrower single-lane cross street.
                write("network.txt", "0,22112211,1,2,3,4", "1,22,0", "2,11,0",
                      "3,22,0", "4,11,0")
                write("mapPosition.txt", "0,0,0,0", "1,-500,0,0", "2,0,-500,0",
                      "3,500,0,0", "4,0,450,0")
            write("vehicleFamily.txt", "2-1,4.8,2,1.5,0,3,-5,1,0,0")
        if feeder:
            # 短い複数車線の直前で1台が分岐し、後続直進車が専用車線から戻る。
            # One car branches off, the following through car must change lanes.
            chain = [0, 5, 3]
            write("network.txt", "0,11112211,1,2,5,4", "1,11,0", "2,11,0",
                  "3,22,5", "4,11,0", "5,221122,0,6,3", "6,11,5")
            write("mapPosition.txt", "0,0,0,0", "1,-520,0,0", "2,0,-400,0",
                  "3,520,0,0", "4,0,400,0", "5,85,0,0", "6,85,-160,0")
        write("init.txt", "NUM_THREAD=1", "FLAG_OUTPUT_RUN_INFO=false",
              f"SPEED_LIMIT_SECTION={speed}",
              f"SPEED_LIMIT_INTERSECTION={speed}", *settings)
        if exit_limit is not None:
            write("speedLimit.txt", f"0,2,{exit_limit}")
        if gap is not None:
            with (p / "init.txt").open("a") as f:
                f.write(f"GAP_ACCEPTANCE_VEHICLE_CROSS={gap}\n")
        requests = [f"11000,1,{turn_goal},2-1,0"] if turn else []
        if lead:
            requests.insert(0, f"{11000-lead},1,3,2-1,0")
        requests.append(f"{11000+offset},3,{goal},2-1,0")
        other = 3
        if crossing:
            truck_speed, other, exit_speed = crossing
            write("vehicleFamily.txt", "2-2,12,2.5,3,0,3,-5,1,0.5,0",
                  "2-1,4.4,1.83,1.315,0,3,-5,1,0.5,0")
            write("speedLimit.txt", f"1,0,{truck_speed}", f"0,3,{exit_speed}")
            requests = [f"6500,{other},{(other + 1) % 4 + 1},2-1,0", "11000,1,3,2-2,0"]
        env = dict(os.environ, EMATES_TEST_OBSERVE="1", OMP_NUM_THREADS="1")
        if blocked:
            requests.insert(0, "1000,3,1,2-1,0")
            env["EMATES_TEST_BLOCKED_EXIT"] = "1"
        if turn_gap is not None:
            env["EMATES_TEST_TURN_GAP_M"] = str(turn_gap)
            env["EMATES_TEST_TURN_ROOM_M"] = str(turn_start[0])
            env["EMATES_TEST_TURN_SPEED_MPS"] = str(turn_start[1])
            if stopped_through:
                env["EMATES_TEST_STOPPED_THROUGH"] = "1"
        if sleeping is not None:
            env["EMATES_TEST_CONFLICT_SLEEP"] = str(sleeping)
        if feeder:
            requests.insert(-1, f"{11000+offset-1000},3,6,2-1,0")
            if occupied_feeder:
                requests.append("23800,6,1,2-1,0")
        if follow_ms:
            requests = [f"1000,3,{goal},2-1,0", f"{1000+follow_ms},3,{goal},2-1,0"]
        if yellow_pair_ms:
            requests = ["1000,3,1,2-1,0", "4000,3,1,2-1,0"]
            env["EMATES_TEST_YELLOW_PAIR"] = str(yellow_pair_ms)
        if storage:
            requests = ["1000,3,1,2-1,0", f"{1000+storage[1]},3,1,2-1,0"]
        if turning_queue:
            # 赤で右折車を並べ、青で順次発進。対向車は通常の発生表から流す。
            # Queue right turns on red. Use normal generation for both approaches.
            lanes, east, turns, through = turning_queue
            write("network.txt", "0," + lanes * 8 + ",1,2,3,4",
                  *(f"{n},{lanes * 2},0" for n in range(1, 5)))
            write("mapPosition.txt", "0,0,0,0", "1,-450,0,0", "2,0,-450,0",
                  f"3,{east},0,0", "4,0,450,0")
            write("vehicleFamily.txt", "2-1,4.8,2,1.5,0,3,-5,1,0,0")
            requests = [f"{t},1,2,2-1,0" for t in turns] + [f"{through},3,1,2-1,0"]
        write("fixedGenerateTable.txt", *requests)
        (p / "signals").mkdir()
        times = [ms for ms, _, _ in phases] + [120000]
        splits = " ".join(str(b-a) for a, b in zip(times, times[1:]))
        write("signals/000000.msf", "0 86400000 120000 " + splits)
        write("signals/000000.msa", str(len(phases)),
              *(f"{a} {1 if ms == walk_at else 2} " + " ".join((b if i == other else RED) + " 2"
                                        for i in (2, 3, 4)) for ms, a, b in phases))
        for node in chain[1:-1]:
            write(f"signals/{node:06d}.msf", "0 86400000 120000 120000")
            write(f"signals/{node:06d}.msa", "1", " ".join([f"{upstream} 2"] * (3 if feeder else 2)))
        if storage:
            change = storage[2]
            write(f"signals/{via:06d}.msf", f"0 86400000 120000 {change} {120000-change}")
            write(f"signals/{via:06d}.msa", "2", "2 0 2 2 0 2", "1 0 2 1 0 2")
        result = subprocess.run(
            [str(DRIVER), "-d", str(p) + "/", "-r", str(seed), "-t", "100000" if turning_queue else "85000" if crossing else "70000", "-s", "-L",
             "--no-generate-random-vehicle", "--no-cache-routing-read", "--no-cache-routing-write"],
            cwd=p, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=45,
            env=env)
        if result.returncode:
            raise AssertionError(result.stdout[-1500:])
        with (p / "motion.csv").open() as f:
            rows = list(csv.DictReader(f))
        stop_file = p / "result/stopCauses.csv"
        if stops is not None:
            with stop_file.open() as f:
                stops.extend(csv.DictReader(f))
        elif stop_file.exists():
            raise AssertionError("stop records must be opt-in")
        diagnostic_file = p / "result/motionDiagnostics.csv"
        if diagnostics is not None:
            with diagnostic_file.open() as f:
                diagnostics.extend(csv.DictReader(f))
        elif diagnostic_file.exists():
            raise AssertionError("motion diagnostics must be opt-in")
    check_motion(rows)
    paths = {}
    for ms, tick in groupby(rows, lambda r: r["ms"]):
        cars = list(tick)
        if any(overlap(a, b) for a, b in combinations(cars, 2)):
            raise AssertionError(f"overlapping bodies at {ms} ms")
        for car in cars:
            paths.setdefault(car["id"], []).append(car)
    if feeder:
        branch = next(k for k, t in paths.items()
                      if t[0]["road"] == "000003000005"
                      and any(r["road"] == "000005000006" for r in t))
        paths.pop(branch)
    # The straight exit and the right turn's approach share an undirected road ID.
    paired = (lead or yellow_pair_ms or storage or follow_ms or blocked
              or (turning_queue and len(turning_queue[2]) == 2))
    if paired:
        # Retain both traces when two cars share an approach.
        approach = STRAIGHT_IN if yellow_pair_ms or storage or follow_ms or blocked else TURN_IN
        same = [key for key, trace in paths.items() if trace[0]["road"] == approach]
        if len(same) != 2:
            raise AssertionError("missing leader or follower")
        leader = paths.pop(same[0])
    paths = {trace[0]["road"]: trace for trace in paths.values()}
    straight_in = (f"{other:012}" if crossing else
                   "".join(f"{node:06d}" for node in sorted(chain[-2:])))
    expected = {TURN_IN, straight_in} if turn else {straight_in}
    if occupied_feeder:
        expected.add("000005000006")
    if set(paths) != expected:
        raise AssertionError("missing approach")
    if paired:
        paths["lead"] = leader
    return paths


def entry(trace):
    return next((int(r["ms"]) for r in trace if r["road"] == JUNCTION), None)


def clearance(row):
    return float(row["room"]) - float(row["length"]) / 2


def at_conflict(right, straight):
    # The oncoming car travels west along a horizontal line.
    y = float(straight[0]["py"])

    def crossing(trace, axis, value):
        for p, q in zip(trace, trace[1:]):
            a, b = float(p[axis]), float(q[axis])
            if a > value >= b:
                w = (a - value) / (a - b)
                return tuple(float(p[k]) + w * (float(q[k]) - float(p[k]))
                             for k in ("ms", "px"))
        raise AssertionError("conflict point not reached")

    t_turn, x = crossing(right, "py", y)
    t_straight, _ = crossing(straight, "px", x)
    return t_turn, t_straight


class JunctionEntry(unittest.TestCase):
    def assertHeld(self, trace, until=70000, approach=STRAIGHT_IN, dt=100):
        held = [r for r in trace if int(r["ms"]) < until]
        self.assertTrue(all(r["road"] == approach for r in held))
        self.assertGreaterEqual(min(map(clearance, held)), -1e-7)
        self.assertEqual(int(held[-1]["ms"]), until - dt)
        self.assertEqual(float(held[-1]["speed"]), 0)

    def test_motion_diagnostics(self):
        phases = [(0, GREEN, GREEN)]
        control = simulate(phases, speed=80, offset=2000)
        flags = ("FLAG_OUTPUT_MOTION_DIAGNOSTICS=true",)
        rows = []
        traced = simulate(phases, speed=80, offset=2000, diagnostics=rows,
                          settings=flags + ("MOTION_TRACE_VEHICLE=all",))
        self.assertEqual(control, traced)
        actual = {(r["ms"], r["id"]): r for trace in control.values() for r in trace}
        self.assertTrue(rows)
        self.assertEqual(len(rows), len({(r["time_ms"], r["vehicle_id"]) for r in rows}))
        for r in rows:
            self.assertNotIn(None, r)
            self.assertIsNotNone(r["turn"])
            key = r["time_ms"], r["vehicle_id"]
            if key in actual:
                self.assertAlmostEqual(float(r["after_mps"]), float(actual[key]["speed"]))
            self.assertAlmostEqual(float(r["actual_mps2"]),
                                   (float(r["after_mps"]) - float(r["before_mps"])) * 10)
            if r["bound"] == "none":
                self.assertEqual((r["room_m"], r["bound_source"]), ("", ""))
        self.assertTrue(any(r["node_id"] == JUNCTION and r["main"] == "1" for r in rows))
        self.assertTrue(any(r["road_id"] == JUNCTION and not r["main"] for r in rows))
        selected = control[STRAIGHT_IN][0]["id"]
        self.assertTrue(any(r["bound"] == "conflict" and r["bound_source"] == selected
                            and r["main"] == "1" and r["clearance_limited"] == "0"
                            for r in rows))
        single = []
        simulate(phases, speed=80, offset=2000, diagnostics=single,
                 settings=flags + ("MOTION_TRACE_VEHICLE=" + selected,))
        self.assertEqual(single, [r for r in rows if r["vehicle_id"] == selected
                                  or "1" in (r["excess"], r["boundary_limited"],
                                             r["clearance_limited"])])
        red = []
        simulate([(0, RED, RED)], turn=False, diagnostics=red,
                 settings=flags + ("MOTION_TRACE_VEHICLE=all",))
        self.assertTrue(any(r["decision"] == "SIGNAL_RED" and r["main"] == "2"
                            and r["bound"] == "signal" and r["bound_source"] == JUNCTION
                            and float(r["stop_room_m"]) >= 0 for r in red))

        # Same car across a signal transition, interleaved cars and a missing tick.
        script = Path(__file__).resolve().parents[2] / "doc/manual/motion_events.py"
        data = [dict(rows[0], vehicle_id=car, time_ms=str(t), actual_mps2=str(a),
                     main=color, excess="1") for car, t, a, color in (
                         ("A", 100, -6, "1"), ("B", 100, -7, "1"),
                         ("A", 200, -12, "3"), ("A", 400, -8, "2"))]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "brakes.csv"
            with path.open("w", newline="") as f:
                w = csv.DictWriter(f, fieldnames=data[0])
                w.writeheader()
                w.writerows(data)
            output = subprocess.check_output([sys.executable, str(script), str(path)], text=True)
        events = list(csv.DictReader(output.splitlines()))
        self.assertEqual(len(events), 3)
        peak = next(r for r in events if r["ticks"] == "2")
        self.assertEqual((peak["vehicle_id"], peak["peak_ms"], peak["main"]), ("A", "200", "3"))
        self.assertEqual(float(peak["peak_mps2"]), 12)


    def test_road_stop_causes(self):
        phases = [(0, RED, RED)]
        paths = simulate(phases, turn=False)
        stops = []
        observed = simulate(phases, turn=False, stops=stops,
                            settings=("FLAG_OUTPUT_STOP_CAUSES=true",))
        self.assertEqual(paths, observed)
        self.assertTrue(any(s["cause"] == "signal" for s in stops))
        self.assertFalse(any(s["cause"] == "admission" for s in stops))
        self.assertEqual(stops[-1]["end_ms"], "70000")
        # Count the last continuous stop independently from the speed trace.
        end = 70000
        for sample in reversed(paths[STRAIGHT_IN]):
            if float(sample["speed"]) > .1:
                break
            end = int(sample["ms"]) - 100
        self.assertEqual(int(stops[0]["start_ms"]), end)
        self.assertEqual(sum(int(s["duration_ms"]) for s in stops), 70000 - end)
        for a, b in zip(stops, stops[1:]):
            self.assertEqual(a["end_ms"], b["start_ms"])

    def test_phase_clearance(self):
        # At 4 km/h the cab is across the stop line but the centre remains
        # upstream on green release. At 5 km/h the centre is already inside.
        # Keep the exit slow to expose the tail after the lane transition.
        for speed, yellow, red, release in ((4, 38000, 41000, 42000),
                                             (5, 39000, 42000, 44000)):
            for leg in (2, 3, 4):
                with self.subTest(speed=speed, leg=leg):
                    paths = simulate([(0, GREEN, RED), (yellow, YELLOW, RED),
                                      (red, RED, RED), (release, RED, GREEN)],
                                     span=50, crossing=(speed, leg, 2))
                    truck, car = paths[TURN_IN], paths[f"{leg:012}"]
                    at_release = next(r for r in truck if int(r["ms"]) == release - 100)
                    self.assertEqual(entry(truck) > release, speed == 4)
                    if speed == 4:
                        self.assertLess(clearance(at_release), 0)
                    self.assertIsNotNone(entry(car))
                    self.assertGreater(entry(car), release)
                    self.assertEqual(car[-1]["road"], f"{(leg + 1) % 4 + 1:06}")
                    if leg == 3:
                        # Opposing through lanes do not conflict.
                        self.assertLess(entry(car), release + 4000)
                        continue
                    # For a perpendicular crossing, the rear must clear
                    # both the centreline and half the traversing car width.
                    edge = float(car[0]["px"]) + float(car[0]["width"]) / 2
                    free = next(int(r["ms"]) for r in truck
                                if float(r["px"]) - float(r["length"]) / 2 >= edge)
                    self.assertHeld(car, free, car[0]["road"])
                    self.assertLess(entry(car), free + 4000)
                    # Do not wait for the whole intersection to become empty.
                    at_entry = next(r for r in truck if int(r["ms"]) == entry(car))
                    if leg == 4:
                        self.assertEqual(at_entry["road"], STRAIGHT_IN)
                        self.assertLess(float(at_entry["x"]), float(at_entry["length"]) / 2)

    def test_start_while_truck_clears(self):
        # 青で発進準備を始めても、後端通過までは停止線手前で止まれること。
        # A clearing truck permits a rolling start on green. Keep enough room
        # to stop at the line, even if the truck brakes unexpectedly.
        release = 23000
        for leg in (2, 4):
            with self.subTest(leg=leg):
                paths = simulate([(0, GREEN, RED), (21500, YELLOW, RED),
                                  (22600, RED, RED), (release, RED, GREEN)],
                                 span=120, crossing=(50, leg, 50))
                truck, car = paths[TURN_IN], paths[f"{leg:012}"]
                edge = float(car[0]["px"]) + float(car[0]["width"]) / 2
                free = next(int(r["ms"]) for r in truck
                            if float(r["px"]) - float(r["length"]) / 2 >= edge)
                waiting = [r for r in car if int(r["ms"]) < free]
                self.assertTrue(all(r["road"] == car[0]["road"] for r in waiting))
                self.assertGreaterEqual(min(map(clearance, waiting)), 0)
                rolling = [r for r in waiting if int(r["ms"]) >= release]
                self.assertTrue(any(float(r["accel"]) > 1 for r in rolling))
                for r in rolling:
                    self.assertGreaterEqual(clearance(r), float(r["speed"])**2 / (2 * 5))
                self.assertGreater(entry(car), free)
                self.assertEqual(int(car[-1]["limits"]), 0)

    def test_right_turn(self):
        for offset in (400, 2900, 3000, 4500):
            with self.subTest(offset=offset):
                timings = []
                for aspect in (GREEN, THROUGH):
                    paths = simulate([(0, GREEN, aspect)], offset=offset)
                    right, straight = entry(paths[TURN_IN]), entry(paths[STRAIGHT_IN])
                    self.assertIsNotNone(right)
                    self.assertIsNotNone(straight)
                    # These are generation offsets, not measured conflict-point gaps.
                    self.assertEqual(right > straight, offset < 3000)
                    timings.append((right, straight))
                self.assertEqual(*timings)

    def test_rolling_turn_clearance(self):
        # 両方向とも青。短い車間で右折車の進入が遅れると、直進車は
        # 交錯を認知した時点で停止線までに止まれない。長い車間は利用する。
        # Both approaches have green. A late yield leaves the straight driver
        # too close to stop. Retain the right turn with a generous opening.
        # 横断歩道で直進経路が分かれても、20 m の基準は交差点入口。
        # An entry crosswalk splits the through path. The 20 m threshold
        # still refers to the entrance, not the start of the central lane.
        walk = ("AUTO_SIDEWALK_SECTION_LANE=1", "DEFAULT_CROSSWALK_WIDTH=5")
        for offset, turn_first, settings in ((2000, False, ()), (5500, True, ()),
                                             (3600, False, walk), (5400, True, walk)):
            with self.subTest(offset=offset, settings=settings):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=offset, skew=True,
                                 settings=settings)
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), turn_first)
                self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)

    def test_queued_turns_on_green(self):
        # 発生を1刻みずらした場合、先行右折車のない場合も確認。
        # Vary through arrival by one tick and remove the first right turn.
        for lanes, east, seed, green, through in (
                ("1", 322, 3, 39000, 26000), ("2", 426.81, 2, 39300, 22000)):
            for delta, turns in ((-100, (10000, 12000)), (0, (10000, 12000)),
                                 (100, (10000, 12000)), (2500, (10000, 12000)),
                                 (0, (12000,))):
                with self.subTest(lanes=lanes, delta=delta, turns=turns):
                    diag = []
                    paths = simulate([(0, RED, RED), (green, GREEN, GREEN)],
                                     speed=80, seed=seed, diagnostics=diag,
                                     settings=("DRIVER_HEADWAY_SPREAD_S=0.14",
                                               "FLAG_OUTPUT_MOTION_DIAGNOSTICS=true"),
                                     turning_queue=(lanes, east, turns, through + delta))
                    self.assertEqual(len(paths), len(turns) + 1)
                    for trace in paths.values():
                        self.assertIsNotNone(entry(trace))
                        self.assertLess(entry(trace), 65000)
                        self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                    self.assertFalse([r for r in diag if r["excess"] == "1"])
                    self.assertEqual(entry(paths[TURN_IN]) < entry(paths[STRAIGHT_IN]),
                                     len(turns) == 1 or delta == 2500)

    def test_yield_after_front_crosses(self):
        # 前端が停止線を通過しても、中心が進入する前なら対向直進車に譲れる。
        # A turner can still wait after its nose crosses the line. The
        # distance back to the line must not become fresh room to start.
        for speed, gap, first in ((5.1, 96.7, False), (4.8, 96.7, False),
                                  (5.1, 180, True)):
            with self.subTest(speed=speed, gap=gap):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=1500,
                                 turn_gap=gap, turn_start=(.25, speed),
                                 settings=("RIGHT_TURN_LANE_LENGTH=50",
                                           "DRIVER_HEADWAY_SPREAD_S=0.14"))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertEqual(int(trace[-1]["contacts"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), first)
                self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)

    def test_restart_against_committed_turn(self):
        # 右折車の中心は入口まで1.057 m。100 ms刻みの最大制動で
        # 3.5 m/sなら1.05 m、3.6 m/sなら1.12 m進む。
        # With 1.057 m to the centre boundary, a turner can still stop
        # from 3.5 m/s (1.05 m), but cannot from 3.6 m/s (1.12 m).
        for speed, committed in ((3.5, False), (3.6, True), (3.98, True)):
            with self.subTest(speed=speed):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=1500,
                                 turn_gap=.37, turn_start=(-1.343, speed),
                                 stopped_through=True)
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertEqual(int(trace[-1]["contacts"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), committed)
                start = next(r for r in straight if int(r["ms"]) == 36100)
                self.assertEqual(float(start["speed"]) == 0, committed)

    def test_turn_gap_before_one_length(self):
        # 遅い右折車が停止線を越えてから譲り、直進車を急停止させない。
        # The turning car must yield before overshooting the line,
        # while still using a generous gap on the same approaches.
        for gap, turn_first in ((120, False), (132, False), (180, True)):
            with self.subTest(gap=gap):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=1500, turn_gap=gap,
                                 settings=("RIGHT_TURN_LANE_LENGTH=50",
                                           "DRIVER_HEADWAY_SPREAD_S=0.14"))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), turn_first)
                self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)

    def test_turn_braking_step(self):
        # 1刻みで停止距離と中心から入口までの距離がともに1車長を切る。
        # 旋回速度まで減速しても通過できる場合や、既に先行する場合と比較。
        # The continuous stopping distance and centre distance both drop
        # below one body length in a single step. Keep turns that can clear
        # even after slowing to turn speed, and already committed turns.
        cases = ((7, 125, False), (7, 130, True), (7.1, 128, True),
                 (7.2, 127, True), (9, 125, True), (7, 145, True))
        for speed, gap, turn_first in cases:
            with self.subTest(speed=speed, gap=gap):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=1500,
                                 turn_gap=gap, turn_start=(5.15, speed),
                                 settings=("RIGHT_TURN_LANE_LENGTH=50", "LMRS_MAX_HEADWAY_S=1.9"))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), turn_first)
                self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)
                if not turn_first:
                    self.assertGreaterEqual(min(clearance(r) for r in turn
                                                if int(r["ms"]) < entry(straight)), -1.e-6)

    def test_turn_before_opposing_yellow_choice(self):
        # 遠方からの黄の暫定停止が通過に変わる場合。十分な間隔も使う。
        # A distant stop preview can still turn into a go. Keep accepting
        # generous gaps and ignore traffic that cannot arrive during yellow.
        phases = [(0, GREEN, GREEN), (36100, YELLOW, YELLOW),
                  (46100, RIGHT, RIGHT), (56100, GREEN, GREEN)]
        for gap in (124, 180, 280):
            with self.subTest(gap=gap):
                paths = simulate(phases, speed=80, offset=1500, turn_gap=gap,
                                 turn_start=(54, 21.8),
                                 settings=("FLAG_YELLOW_LOGIT=true", "FLAG_YELLOW_CLEARANCE=true",
                                           "RIGHT_TURN_LANE_LENGTH=50",
                                           "DRIVER_HEADWAY_SPREAD_S=0.14"))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), gap != 124)
                self.assertEqual(entry(straight) < 46100, gap != 280)
                if gap != 280:
                    self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)

    def test_slowing_turn_on_green(self):
        # 青でも旋回減速で到着が遅れる。隣の十分な車間は維持する。
        # Braking can delay entry on green too. Keep the next usable opening.
        for gap in (142, 144):
            with self.subTest(gap=gap):
                paths = simulate([(0, GREEN, GREEN)], speed=80, offset=1500,
                                 narrow=True, turn_gap=gap, turn_start=(50, 19.8),
                                 settings=("RIGHT_TURN_LANE_LENGTH=50", "LMRS_MAX_HEADWAY_S=1.9"))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(entry(turn) < entry(straight), gap == 144)
                if gap == 142:
                    self.assertGreaterEqual(min(clearance(r) for r in turn
                                                if int(r["ms"]) < entry(straight)), -1.e-6)

    def test_slowing_turn_on_yellow(self):
        # 減速中の右折車の入口到着と1車長手前での判断。隣接する
        # 十分な車間まで塞がず、直進車の急停止と赤への持ち越しを防ぐ。
        # Cover both arrival and the one-length switch during braking.
        # Keep the next usable gap and do not strand through traffic on red.
        phases = [(0, GREEN, GREEN), (36100, YELLOW, YELLOW),
                  (46100, RIGHT, RIGHT), (56100, GREEN, GREEN)]
        for narrow, room, speed, gap, turn_first in (
                (True, 50, 19.8, 142, False), (True, 50, 19.8, 144, True),
                (True, 43, 19.5, 133, False), (True, 43, 19.5, 135, True),
                (False, 9, 7.9, 125, False), (False, 9, 7.9, 150, True)):
            with self.subTest(room=room, gap=gap):
                settings = (("LMRS_MAX_HEADWAY_S=1.9", "YELLOW_REACTION_TIME=1.1")
                            if narrow else ("DRIVER_HEADWAY_SPREAD_S=0.14",))
                paths = simulate(phases, speed=80, offset=1500, narrow=narrow,
                                 turn_gap=gap, turn_start=(room, speed),
                                 settings=("FLAG_YELLOW_LOGIT=true", "FLAG_YELLOW_CLEARANCE=true",
                                           "RIGHT_TURN_LANE_LENGTH=50", *settings))
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in (turn, straight):
                    self.assertIsNotNone(entry(trace))
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertLess(entry(straight), 46100)
                self.assertEqual(entry(turn) < entry(straight), turn_first)
                if not turn_first:
                    self.assertGreaterEqual(min(clearance(r) for r in turn
                                                if int(r["ms"]) < entry(straight)), -1.e-6)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)

    def test_restart_conflict_gap(self):
        # Use a stationary queue head. A silent split on the opposing
        # approach must not decide whether the same gap is accepted.
        cases = [(speed, span, release, offset, 3, 2, None, offset == 15000)
                 for speed, span, release in ((50, 150, 34000), (80, 520, 49500),
                                              (100, 730, 53500))
                 for offset in (12500, 15000)]
        cases += [
            (50, 150, 34000, 15500, 3, 2, None, True),
            (50, 150, 34000, 15500, 3, 3, None, True),
            (50, 150, 34000, 15000, 5, 2, None, False),
            (50, 150, 34000, 15000, 3, 2, 10, False),
        ]
        for speed, span, release, offset, gap, jam, limit, go in cases:
            for split in ((), (40,)):
                with self.subTest(speed=speed, offset=offset, gap=gap, jam=jam,
                                  limit=limit, split=split):
                    paths = simulate([(0, RED, GREEN), (release, GREEN, GREEN)],
                                     speed=speed, span=span, offset=offset, gap=gap,
                                     settings=(f"JAM_DISTANCE_PASSENGER={jam}",),
                                     splits_at=split, exit_limit=limit)
                    right = paths.pop(TURN_IN)
                    straight, = paths.values()
                    before = next(r for r in right if int(r["ms"]) == release - 100)
                    self.assertLess(float(before["speed"]), .1)
                    self.assertAlmostEqual(clearance(before), jam, delta=.1)
                    turn_ms, through_ms = at_conflict(right, straight)
                    self.assertEqual(turn_ms < through_ms, go)
                    if go:
                        self.assertGreaterEqual(through_ms - turn_ms, gap * 1000)
                        self.assertLess(entry(right) - release, 2500)
                    else:
                        self.assertGreater(entry(right), through_ms)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -1.e-6)
                    for trace in (right, straight):
                        self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_gap_parameter(self):
        for gap in (2, 4):
            with self.subTest(gap=gap):
                paths = simulate([(0, GREEN, THROUGH)], offset=2600, gap=gap)
                self.assertEqual(entry(paths[TURN_IN]) < entry(paths[STRAIGHT_IN]), gap == 2)

    def test_protected_turn(self):
        paths = simulate([(0, RIGHT, RIGHT)])
        self.assertIsNotNone(entry(paths[TURN_IN]))
        self.assertHeld(paths[STRAIGHT_IN])

    def test_constant_red(self):
        for speed, span in ((50, 150), (100, 650)):
            with self.subTest(speed=speed):
                trace = simulate([(0, RED, RED)], turn=False, speed=speed,
                                 span=span)[STRAIGHT_IN]
                self.assertHeld(trace)
                self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_downstream_stop_line(self):
        # 中間交差点の有無で同じ停止線への制動が変わらないこと。
        # Segmenting a straight road must preserve braking for the same stop line.
        # Earlier, gentler braking leaves a few mm/s at 65 s. Allow the
        # same extra settling time on every approach before checking restart.
        release = 68000
        phases = [(0, RED, RED), (release, GREEN, GREEN)]
        reference = simulate(phases, turn=False, span=822, speed=80)[STRAIGHT_IN]
        for splits_at in ((22,), (22, 40)):
            with self.subTest(splits_at=splits_at):
                trace, = simulate(phases, turn=False, span=822, speed=80,
                                  splits_at=splits_at).values()
                approach = "000000000005"
                last = [r for r in trace if r["road"] == approach]
                self.assertTrue(last)
                at_65 = next(r for r in last if int(r["ms"]) == 64900)
                self.assertLess(float(at_65["speed"]), 0.01)
                self.assertHeld(last, release, approach)
                self.assertIsNotNone(entry(trace))
                self.assertGreater(entry(trace), release)
                self.assertEqual(int(trace[-1]["limits"]), 0)
                self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertEqual(len(trace), len(reference))
                for row, expected in zip(trace, reference):
                    self.assertEqual(row["ms"], expected["ms"])
                    for key in ("px", "speed"):
                        self.assertAlmostEqual(float(row[key]), float(expected[key]), delta=1e-6)

    def test_dedicated_feeder(self):
        # 直進予定の対向車は、上流分岐後に右折専用車線から直進車線へ移る。
        # Anticipate the through opponent before its mandatory lane change.
        paths = simulate([(0, GREEN, GREEN)], offset=1800, speed=80, feeder=True)
        through, turning = paths["000003000005"], paths[TURN_IN]
        self.assertTrue(any(int(r["changing"]) for r in through))
        self.assertLess(entry(through), entry(turning))
        for trace in paths.values():
            self.assertEqual(int(trace[-1]["limits"]), 0)
            self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_dedicated_feeder_delayed_shift(self):
        # 同一の二車線上で直進予定車がしばらく右折専用車線を走る。
        # The through car travels in the turn-only lane before a necessary shift.
        for offset in (600, 700, 800):
            with self.subTest(offset=offset):
                paths = simulate(
                    [(0, GREEN, GREEN)], offset=offset, speed=80, feeder=True,
                    settings=("LMRS_DISTANCE_M=46", "LMRS_TIME_S=1"))
                straight, right = paths["000003000005"], paths[TURN_IN]
                approach = [r for r in straight if r["road"] == "000000000005"]
                change = next(r for r in approach if int(r["changing"]))
                self.assertGreater(int(change["ms"]) - int(approach[0]["ms"]), 1000)
                self.assertNotEqual(approach[0]["lane"], change["lane"])
                self.assertIn(TURN_IN, {r["road"] for r in straight})
                self.assertIsNotNone(entry(straight))
                self.assertIsNotNone(entry(right))
                self.assertLess(entry(straight), entry(right))
                for trace in (straight, right):
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertEqual(int(trace[-1]["contacts"]), 0)

    def test_pending_through_ahead_of_occupied_lane(self):
        # 直進車線を低速車が先に占有。隣の専用車線から高速車が前方へ合流。
        # A slower car occupies the through lane before a faster car merges ahead.
        paths = simulate([(0, GREEN, GREEN)], offset=700, speed=80, feeder=True,
                         occupied_feeder=True, settings=("LMRS_DISTANCE_M=46", "LMRS_TIME_S=1"))
        fast, slow, right = (paths[k] for k in ("000003000005", "000005000006", TURN_IN))
        fast_in = [r for r in fast if r["road"] == "000000000005"]
        slow_in = {r["ms"]: r for r in slow if r["road"] == "000000000005"}
        idx = next(i for i, r in enumerate(fast_in) if int(r["changing"]))
        self.assertGreater(idx, 0)
        before, merging = fast_in[idx-1:idx+1]
        other = slow_in[before["ms"]]
        self.assertIn(fast_in[0]["ms"], slow_in)
        self.assertNotEqual(before["lane"], other["lane"])
        self.assertLess(clearance(before), clearance(other))
        self.assertGreater(float(before["speed"]), float(other["speed"]))
        self.assertEqual(merging["lane"], slow_in[merging["ms"]]["lane"])
        for trace in (fast, slow, right):
            self.assertIsNotNone(entry(trace))
        self.assertLess(entry(fast), entry(slow))
        self.assertLess(entry(slow), entry(right))
        for trace in (right, fast, slow):
            self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
            self.assertEqual(int(trace[-1]["limits"]), 0)
            self.assertEqual(int(trace[-1]["contacts"]), 0)

    def test_dedicated_feeder_turn_control(self):
        # 本当に対向右折する場合、隣車線の直進車を仮定しない。
        # Do not invent a through movement for an actual opposing turn.
        def paired(offset):
            return simulate(
                [(0, GREEN, GREEN)], offset=offset, speed=80, feeder=True,
                goal=4, settings=("LMRS_DISTANCE_M=46", "LMRS_TIME_S=1"))

        free = paired(12000)[TURN_IN]
        paths = paired(700)
        opposing, right = paths["000003000005"], paths[TURN_IN]
        self.assertFalse(any(int(r["changing"]) for r in opposing))
        self.assertIsNotNone(entry(opposing))
        self.assertIsNotNone(entry(right))
        self.assertEqual(entry(right), entry(free))
        self.assertEqual([(r["ms"], r["speed"]) for r in right],
                         [(r["ms"], r["speed"]) for r in free])
        for trace in (opposing, right):
            self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
            self.assertEqual(int(trace[-1]["limits"]), 0)
            self.assertEqual(int(trace[-1]["contacts"]), 0)

    def test_sleeping_front(self):
        # 休止中の相手が前端を出しているときだけ早めに減速する。
        # Retain the cue only when the sleeping opponent is already committed.
        for room in (0, -.47):
            with self.subTest(room=room):
                paths = simulate([(0, GREEN, GREEN)], speed=80, span=520, sleeping=room)
                turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
                other = next(r for r in straight if int(r["ms"]) == 15400)
                self.assertAlmostEqual(clearance(other), room)
                self.assertEqual(float(other["speed"]), 0)
                first = next(r for r in turn if int(r["ms"]) == 14100)
                self.assertEqual(float(first["accel"]) < 0, room < 0)
                self.assertLess(entry(straight), entry(turn))
                self.assertEqual(int(turn[-1]["limits"]), 0)

    def test_sleeping_front_blocked_exit(self):
        # 出口の列が動く前でも、交錯域に届かない対向車の前を右折できる。
        # The turn clears before the opposing queue restarts. The through
        # car must keep waiting until its own exit actually opens.
        paths = simulate([(0, GREEN, GREEN)], speed=80, span=150, sleeping=-1, blocked=True)
        turn, straight = paths[TURN_IN], paths[STRAIGHT_IN]
        self.assertLess(entry(turn), 34000)
        self.assertGreaterEqual(entry(straight), 34000)
        self.assertTrue(any(r["road"] == "000000000002" and int(r["ms"]) < 34000 for r in turn))
        self.assertEqual(int(turn[-1]["limits"]), 0)

    def test_oncoming_lookahead(self):
        # 道路の分割により対向車が見えなくなってはならない。
        # A green intermediate junction must not hide a conflicting arrival.
        reference = simulate([(0, GREEN, GREEN)], offset=1800, speed=80, span=520)
        for splits in ((75,), (22, 40)):
            for goal, aspect in ((1, GREEN), (1, THROUGH), (2, GREEN)):
                with self.subTest(splits=splits, goal=goal, aspect=aspect):
                    paths = simulate([(0, GREEN, aspect)], offset=1800,
                                     speed=80, span=520, splits_at=splits, goal=goal)
                    turning = paths[TURN_IN]
                    opposing, = (p for name, p in paths.items() if name != TURN_IN)
                    self.assertIsNotNone(entry(opposing))
                    self.assertIsNotNone(entry(turning))
                    self.assertLess(entry(opposing), entry(turning))
                    if goal == 1 and aspect == GREEN:
                        self.assertEqual(entry(opposing), entry(reference[STRAIGHT_IN]))
                        self.assertEqual(entry(turning), entry(reference[TURN_IN]))
                    for trace in paths.values():
                        self.assertEqual(int(trace[-1]["limits"]), 0)
                        self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_projected_flashing_yellow(self):
        # 黄点滅は徐行通過。速度設定を揃えて信号の通過可否だけを比較する。
        # Isolate permission from speed by matching creep and approach speeds.
        flashing = "5 0"
        # Also cover a slower creep setting at the target and upstream.
        for target, upstream, creep, first in (
                (flashing, GREEN, 80, True), (GREEN, flashing, 80, True),
                (flashing, GREEN, 15, True), (GREEN, flashing, 15, False)):
            with self.subTest(target=target, upstream=upstream, creep=creep):
                paths = simulate([(0, GREEN, target)], offset=1800,
                                 speed=80, span=520, splits_at=(75,),
                                 upstream=upstream, settings=(f"VELOCITY_CREEP={creep}",))
                opposing = entry(paths["000003000005"])
                turning = entry(paths[TURN_IN])
                self.assertIsNotNone(opposing)
                self.assertIsNotNone(turning)
                self.assertEqual(opposing < turning, first)
                for trace in paths.values():
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_no_projected_conflict(self):
        # 信号待ち，右折同士，十分な時間差では不要な減速を行わない。
        # Compare to an unopposed turn. A red upstream or target signal,
        # non-crossing turns or a sufficient gap must not induce yielding.
        def turn(aspect=GREEN, phases=None, **options):
            return simulate(phases or [(0, GREEN, aspect)], speed=80, span=520,
                            splits_at=(75,), **options)[TURN_IN]
        reference = turn(offset=14000)
        self.assertIsNotNone(entry(reference))
        short_yellow = [(0, GREEN, GREEN), (36000, GREEN, YELLOW), (39000, GREEN, RED)]
        for trace in (turn(RED, offset=1800), turn(offset=1800, upstream=RED),
                      turn(offset=1800, goal=4), turn(THROUGH, offset=1800, goal=2),
                      turn(offset=1800, phases=short_yellow)):
            self.assertEqual(entry(trace), entry(reference))
            self.assertEqual(len(trace), len(reference))
            for row, expected in zip(trace, reference):
                self.assertAlmostEqual(float(row["speed"]), float(expected["speed"]), delta=1e-6)
        self.assertEqual(entry(turn(offset=3600)), entry(reference))

    def test_following_turn_preparation(self):
        # 直進する先行車が交差点に入る前から旋回と対向車に備える。
        # Start slowing before the through leader enters the intersection,
        # including a control with a large enough gap to turn first.
        for destination, offset in ((2, 2800), (2, 6000), (4, 6000)):
            with self.subTest(destination=destination, offset=offset):
                paths = simulate([(0, GREEN, GREEN)], offset=offset,
                                 speed=100, span=730, lead=1200, turn_goal=destination)
                leader, turn, straight = paths["lead"], paths[TURN_IN], paths[STRAIGHT_IN]
                for trace in paths.values():
                    self.assertIsNotNone(entry(trace))
                self.assertLess(entry(leader), entry(turn))
                self.assertTrue(any(float(r["accel"]) < -0.2 for r in turn
                                    if int(r["ms"]) < entry(leader)))
                self.assertEqual(entry(straight) < entry(turn), offset == 2800)
                for trace in paths.values():
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_phase_change(self):
        # With 3 s of yellow there is enough room to brake normally. For a
        # shorter warning, bracket the last step with the front still upstream.
        for change, warning in ((24500, 3000), (25500, 3000), (25500, 200), (25600, 200)):
            with self.subTest(change=change, warning=warning):
                paths = simulate([(0, GREEN, GREEN), (change-warning, YELLOW, YELLOW),
                                  (change, RIGHT, RIGHT), (change+10000, RED, RED),
                                  (50000, GREEN, GREEN)])
                straight, right = paths[STRAIGHT_IN], paths[TURN_IN]
                before = next(r for r in straight if int(r["ms"]) == change - 100)
                self.assertLess(entry(right), change + 10000)
                if change <= 25500:
                    self.assertGreaterEqual(clearance(before), 0)
                    self.assertHeld(straight, 50000)
                    self.assertGreater(entry(straight), 50000)
                    if warning == 3000:
                        self.assertEqual(int(straight[-1]["limits"]), 0)
                        self.assertGreaterEqual(min(float(r["accel"]) for r in straight), -5.000001)
                    else:
                        self.assertGreater(int(straight[-1]["limits"]), 0)
                else:
                    self.assertLess(clearance(before), 0)
                    self.assertLess(entry(straight), entry(right))
                    clearing = [r for r in right if change <= int(r["ms"]) <= entry(straight)]
                    self.assertTrue(clearing)
                    self.assertTrue(all(float(r["accel"]) <= 0 for r in clearing))

    def test_yellow_stopping_distance(self):
        # At 23 s the front is ~34 m away at 12.8 m/s. The emergency
        # threshold is ~16 m and the default decision distance is ~40 m.
        for settings, proceed in (((), True), (("YELLOW_REACTION_TIME=0",), False),
                                  (("YELLOW_NORMAL_DECELERATION=5",), False),
                                  (("YELLOW_NORMAL_DECELERATION=99",), False)):
            with self.subTest(settings=settings):
                trace = simulate([(0, RED, GREEN), (23000, RED, YELLOW),
                                  (23200, GREEN, YELLOW), (26000, RED, RED),
                                  (50000, GREEN, GREEN)], turn=False,
                                 settings=settings)[STRAIGHT_IN]
                self.assertEqual(int(trace[-1]["limits"]), 0)
                self.assertIsNotNone(entry(trace))
                if proceed:
                    self.assertLess(entry(trace), 26000)
                else:
                    self.assertHeld(trace, 50000)

    def test_yellow_logit(self):
        opts = ("FLAG_YELLOW_LOGIT=true", "YELLOW_LOGIT_BETA=0")
        # Equal odds inside the feasible band. The same encounter must give
        # the same result even if another approach changes mid-yellow.
        choices = set()
        for seed in range(1, 9):
            for split in (False, True):
                phases = [(0, RED, GREEN), (23000, RED, YELLOW)]
                if split:
                    phases.append((23200, GREEN, YELLOW))
                phases += [(26000, RED, RED), (50000, GREEN, GREEN)]
                trace = simulate(phases, turn=False, settings=opts, seed=seed)[STRAIGHT_IN]
                self.assertEqual(int(trace[-1]["limits"]), 0)
                self.assertIsNotNone(entry(trace))
                go = entry(trace) < 26000
                if not go:
                    self.assertHeld(trace, 50000)
                if not split:
                    first = trace
                    choices.add(go)
                else:
                    self.assertEqual(trace, first)
        self.assertEqual(choices, {False, True})

        # A red approach cannot inherit someone else's permission. A late
        # yellow inside braking distance cannot demand an emergency stop.
        for prior, go in ((RED, False), (GREEN, True)):
            trace = simulate([(0, RED, prior), (24500, RED, YELLOW), (26500, RED, RED),
                              (50000, GREEN, GREEN)], settings=opts, turn=False)[STRAIGHT_IN]
            self.assertEqual(entry(trace) < 26500, go)
            self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_shared_yellow_decision(self):
        # The turning driver must yield to an oncoming driver who chose go.
        outcomes = set()
        for seed in range(1, 9):
            paths = simulate([(0, GREEN, GREEN), (23000, YELLOW, YELLOW),
                              (26000, RIGHT, RIGHT), (36000, RED, RED),
                              (50000, GREEN, GREEN)], seed=seed,
                             settings=("FLAG_YELLOW_LOGIT=true", "YELLOW_LOGIT_BETA=0"))
            straight, turn = paths[STRAIGHT_IN], paths[TURN_IN]
            self.assertEqual(int(straight[-1]["limits"]), 0)
            self.assertEqual(int(turn[-1]["limits"]), 0)
            go = entry(straight) < 26000
            self.assertEqual(entry(straight) < entry(turn), go)
            self.assertLess(entry(turn), 36000)
            outcomes.add(go)
        self.assertEqual(outcomes, {False, True})

    def test_yellow_preview_before_choice(self):
        # Both onsets are in the extended preview range. Moving the onset
        # without changing the feasible choices must not shift the draw.
        settings = ("FLAG_YELLOW_LOGIT=true", "YELLOW_LOGIT_BETA=0")
        outcomes = set()
        for seed in range(1, 9):
            decisions = []
            for start in (44900, 45600):
                with self.subTest(seed=seed, start=start):
                    trace = simulate([(0, RED, GREEN), (start, RED, YELLOW),
                                      (53500, RED, RED), (65000, RED, GREEN)],
                                     turn=False, offset=0, speed=80, span=700,
                                     seed=seed, settings=settings)[STRAIGHT_IN]
                    before = next(r for r in trace if int(r["ms"]) == start - 100)
                    self.assertGreater(clearance(before), 70.)
                    self.assertLess(clearance(before), 100.)
                    go = entry(trace) < 53500
                    if not go:
                        self.assertHeld(trace, 65000)
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                    decisions.append(go)
            self.assertEqual(*decisions)
            outcomes.update(decisions)
        self.assertEqual(outcomes, {False, True})

    def test_storage_clears_before_arrival(self):
        # 先行車が減速を始めても、停止線に達する前に確実に空く。
        # Even at maximum braking the leader frees the exit before arrival.
        paths = simulate([(0, GREEN, GREEN)], turn=False, span=600, speed=80,
                         storage=(90, 1800, 60000))
        follower = {int(r["ms"]): r for r in paths[STRAIGHT_IN]}
        checked = 0
        for lead in paths["lead"]:
            if lead["road"] != "000000000005":
                continue
            t = int(lead["ms"])
            before = follower[t]
            room = float(lead["x"]) - float(lead["length"]) / 2
            required = float(before["length"]) + 2
            if room >= required:
                break
            self.assertEqual(before["road"], STRAIGHT_IN)
            self.assertLess(float(lead["accel"]), 0)
            # At the known acceleration bounds, compare one full second.
            self.assertLess(float(before["speed"]) + 3 * .55, clearance(before))
            self.assertGreater(room + float(lead["speed"]) - 5 * .55, required)
            # No stop-line braking pulse. The downstream red still applies.
            self.assertGreaterEqual(float(follower[t+100]["accel"]), 0)
            checked += 1
        self.assertGreater(checked, 1)
        for trace in paths.values():
            stopped = next(r for r in trace if int(r["ms"]) == 59000)
            self.assertEqual(stopped["road"], "000000000005")
            self.assertEqual(float(stopped["speed"]), 0)
            self.assertGreaterEqual(clearance(stopped), 0)
            self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_storage_occupied(self):
        # 低速で減速する車・停止車で実際に空きが不足する場合は待機を維持する。
        # The short exit is full. Approach a crawling or already stopped car.
        release = 65000
        for interval in (3000, 15000):
            with self.subTest(interval=interval):
                paths = simulate([(0, GREEN, GREEN)], turn=False, span=300, speed=30,
                                 storage=(20, interval, release))
                lead = {int(r["ms"]): r for r in paths["lead"]}
                trace = paths[STRAIGHT_IN]
                arriving = next(r for r in trace if clearance(r) < 8)
                tail = lead[int(arriving["ms"])]
                self.assertEqual(tail["road"], "000000000005")
                if interval == 3000:
                    self.assertGreater(float(tail["speed"]), 0)
                    self.assertLess(float(tail["accel"]), 0)
                else:
                    self.assertEqual(float(tail["speed"]), 0)
                rear = float(tail["x"]) - float(tail["length"]) / 2
                self.assertLess(rear + float(tail["speed"])**2 / 10,
                                float(arriving["length"]) + 2)
                self.assertHeld(trace, release)
                self.assertGreater(entry(trace), release)
                self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_yellow_braking_follower(self):
        # 追従減速が必要になる直前。黄が短ければ手前で停止、長ければ通過。
        # A braking leader removes the follower's margin in the shorter yellow.
        release = 64000

        def run(red, logit, *options):
            phases = [(0, GREEN, GREEN), (red - 10000, GREEN, YELLOW),
                      (red, RIGHT, RIGHT), (release, GREEN, GREEN)]
            paths = simulate(phases, turn=False, span=700, speed=80, storage=(40, 2000, 60000),
                             settings=(f"FLAG_YELLOW_LOGIT={logit}", "YELLOW_REACTION_TIME=1.1",
                                       *options))
            self.assertLess(entry(paths["lead"]), red)
            return paths[STRAIGHT_IN]

        for logit in ("false", "true"):
            with self.subTest(logit=logit):
                held = run(41900, logit, "FLAG_YELLOW_CLEARANCE=true")
                self.assertHeld(held, release)
                self.assertGreater(entry(held), release)
                through = run(44000, logit, "FLAG_YELLOW_CLEARANCE=true")
                self.assertLess(entry(through), 44000)
                for trace in (held, through):
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

        # 無指定と明示無効は同じ走行。 Default and explicit off agree.
        default = run(41900, "true")
        disabled = run(41900, "true", "FLAG_YELLOW_CLEARANCE=false")
        self.assertEqual([r["speed"] for r in default], [r["speed"] for r in disabled])

    def test_yellow_exit_queue_and_turn_following(self):
        # 黄の残りに対して流出先の車列や旋回中の前車への追従で失速する。
        # A queue beyond the junction or a turning leader can delay crossing.
        release = 65000

        def check(red, stop, *, logit=True, settings=(), **kwargs):
            phases = [(0, RED, GREEN), (red - 10000, RED, YELLOW),
                      (red, RED, RED), (release, RED, GREEN)]
            paths = simulate(phases, turn=False, speed=80,
                             settings=(f"FLAG_YELLOW_LOGIT={str(logit).lower()}",
                                       "FLAG_YELLOW_CLEARANCE=true",
                                       "YELLOW_REACTION_TIME=1.1", *settings),
                             **kwargs)
            self.assertLess(entry(paths["lead"]), red)
            trace = paths[STRAIGHT_IN]
            self.assertEqual(int(trace[-1]["limits"]), 0)
            self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
            if stop:
                self.assertHeld(trace, release)
                self.assertGreater(entry(trace), release)
            else:
                last = next(r for r in trace if int(r["ms"]) == red - 100)
                self.assertTrue(last["road"] != STRAIGHT_IN or clearance(last) < 0)

        # 同じ出口でも黄に余裕があれば通す。遠方の列は最後の刻みも妨げない。
        # Allow more time to cross by delaying red. A distant queue must not
        # prevent crossing on the final step of yellow.
        for logit in (False, True):
            for distance, red, stop in ((35, 48900, True), (35, 49500, False),
                                        (140, 48700, False)):
                with self.subTest(logit=logit, distance=distance, red=red):
                    check(red, stop, span=600, storage=(distance, 14000, 58500), logit=logit)

        for goal in (2, 4):
            for red, stop in ((31700, True), (32500, False)):
                with self.subTest(goal=goal, red=red):
                    check(red, stop, span=455, goal=goal, follow_ms=2000, seed=5,
                          settings=("DRIVER_HEADWAY_SPREAD_S=0.14",))

    def test_yellow_accelerating_follower(self):
        # 通過までの余裕が1刻み未満。青の対照走行で判断前の状態を確認する。
        # A still-accelerating follower would need the last tick of yellow.
        # Check the unbraked state on a matched all-green approach.
        red, release = 37100, 57100
        inputs = dict(turn=False, span=598.1, speed=80, storage=(90, 1800, 60000),
                      settings=("FLAG_YELLOW_LOGIT=true", "FLAG_YELLOW_CLEARANCE=true"))
        control = simulate([(0, GREEN, GREEN)], **inputs)[STRAIGHT_IN]
        before = next(r for r in control if int(r["ms"]) == red - 2400 - 100)
        speed = float(before["speed"])
        self.assertGreater(float(before["accel"]), 0)
        self.assertTrue(before["front"])
        self.assertGreater(clearance(before), speed**2 / 10)
        self.assertLess(clearance(before), speed * 2.4)
        self.assertGreater(clearance(before), speed * 2.3)
        paths = simulate([(0, GREEN, GREEN), (red - 10000, GREEN, YELLOW),
                          (red, RIGHT, RIGHT), (release, GREEN, GREEN)], **inputs)
        self.assertLess(entry(paths["lead"]), red)
        trace = paths[STRAIGHT_IN]
        self.assertHeld(trace, release)
        self.assertGreater(entry(trace), release)
        self.assertEqual(int(trace[-1]["limits"]), 0)
        self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_committed_yellow_clearance(self):
        # 黄で既に停止不能、直進・出口に空き・全赤内に後端退出可能な場合だけ。
        # Only the next tick after an unavoidable yellow decision can use all-red.
        for logit in ("false", "true"):
            for mode in ("clear", "off", "late", "short", "arrow", "green", "walk", "direct"):
                with self.subTest(logit=logit, mode=mode):
                    red = 44900 if mode == "late" else 45000
                    release = red + (300 if mode == "short" else 3000)
                    opposing = {"arrow": RIGHT, "green": GREEN}.get(mode, RED)
                    phases = [(0, RED, GREEN)]
                    if mode != "direct":
                        phases.append((44000, RED, YELLOW))
                    phases.extend([(red, opposing, RED), (release, GREEN, RED),
                                   (56000, RED, GREEN)])
                    settings = (f"FLAG_YELLOW_LOGIT={logit}",)
                    if mode != "off":
                        settings += ("FLAG_YELLOW_CLEARANCE=true",)
                    tr = simulate(phases, turn=False, speed=80, span=600,
                                  walk_at=red if mode == "walk" else None,
                                  settings=settings)[STRAIGHT_IN]
                    prior = next(r for r in tr if int(r["ms"]) == red - 100)
                    self.assertGreater(clearance(prior), 0)
                    if mode != "clear":
                        self.assertHeld(tr, 56000)
                        continue
                    front = next(r for r in tr if int(r["ms"]) == red)
                    self.assertLess(clearance(front), 0)
                    rear = next(r for r in tr if r["road"] == TURN_IN
                                and float(r["x"]) >= float(r["length"]) / 2)
                    self.assertLess(int(rear["ms"]), release)
                    self.assertEqual(int(tr[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in tr), -5.000001)

    def test_yellow_following_at_step_boundary(self):
        # 等速予測は黄の最終刻みに越線するが、追従減速では届かない。
        # Coasting predicts a last-tick crossing, following makes it too late.
        yellow, red, release = 8400, 10800, 30800
        for dt in (50, 100, 200):
            for logit in ("false", "true"):
                with self.subTest(dt=dt, logit=logit):
                    paths = simulate([(0, RED, GREEN), (yellow, RED, YELLOW),
                                      (red, RED, RED), (release, RED, GREEN)],
                                     turn=False, speed=80, span=700, yellow_pair_ms=dt,
                                     settings=(f"FLAG_YELLOW_LOGIT={logit}",))
                    self.assertLess(entry(paths["lead"]), red)
                    trace = paths[STRAIGHT_IN]
                    start = next(r for r in trace if int(r["ms"]) == yellow - dt)
                    speed = float(start["speed"])
                    self.assertLess(float(start["accel"]), 0.)
                    self.assertGreater(clearance(start), speed**2 / 10.)
                    self.assertGreater(clearance(start), speed * (red - yellow - dt) / 1000)
                    self.assertLess(clearance(start), speed * (red - yellow) / 1000)
                    self.assertHeld(trace, release, dt=dt)
                    self.assertGreater(entry(trace), release)
                    self.assertEqual(int(trace[-1]["limits"]), 0)
                    self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_yellow_feasibility(self):
        # A short yellow encourages early braking when feasible. A late
        # onset inside the physical braking distance still permits passage.
        for start, leave in ((23000, False), (24500, True)):
            with self.subTest(start=start):
                trace = simulate([(0, RED, GREEN), (start, RED, YELLOW),
                                  (start+1700, RED, RED), (50000, GREEN, GREEN)],
                                 turn=False, settings=("YELLOW_REACTION_TIME=5",)
                                 if not leave else ("YELLOW_REACTION_TIME=0",
                                                    "YELLOW_NORMAL_DECELERATION=99"))[STRAIGHT_IN]
                self.assertEqual(int(trace[-1]["limits"]), 0)
                if leave:
                    self.assertLess(entry(trace), start+1700)
                else:
                    self.assertHeld(trace, 50000)

    def test_yellow_observation_distance(self):
        # At 80 km/h the normal decision distance exceeds the former horizon.
        for settings in ((), ("FLAG_YELLOW_LOGIT=true",)):
            with self.subTest(settings=settings):
                trace = simulate([(0, RED, GREEN), (41000, RED, YELLOW),
                                  (43400, RED, RED), (65000, RED, GREEN)],
                                 turn=False, speed=80, span=600,
                                 settings=settings)[STRAIGHT_IN]
                before = next(r for r in trace if int(r["ms"]) == 40900)
                speed = float(before["speed"])
                self.assertGreater(clearance(before), 55.)
                self.assertLess(clearance(before), speed + speed**2 / 6)
                self.assertTrue(all(float(r["accel"]) < 0 for r in trace
                                    if 41000 <= int(r["ms"]) < 43400))
                self.assertHeld(trace, 65000)
                self.assertEqual(int(trace[-1]["limits"]), 0)

    def test_turning_yellow_feasibility(self):
        # 黄開始時、左右折車は停止線まで約49.6 m、速度約21.3 m/s。
        # 2.4秒間の等速走行では届くが、旋回に備えて減速すると届かない。
        # At yellow onset a turning vehicle could reach the line by coasting
        # for 2.4 s, but not while slowing for the turn. A longer yellow
        # must still allow the turn. Goal 1 is straight, 2 left and 4 right.
        yellow, release = 42800, 65000
        logit = ("FLAG_YELLOW_LOGIT=true",)
        for goal, duration, proceed, settings in (
                (1, 2400, True, ()), (2, 2400, False, ()), (4, 2400, False, ()),
                (2, 2400, False, logit), (4, 2400, False, logit),
                (2, 5000, True, ()), (4, 5000, True, logit),
                (2, 2400, True, ("VELOCITY_AT_TURNING_LEFT=80",)),
                (4, 2400, True, ("VELOCITY_AT_TURNING_RIGHT=80",))):
            with self.subTest(goal=goal, duration=duration, settings=settings):
                red = yellow + duration
                trace = simulate([(0, RED, GREEN), (yellow, RED, YELLOW),
                                  (red, RED, RED), (release, RED, GREEN)],
                                 turn=False, speed=80, span=600, goal=goal,
                                 settings=settings)[STRAIGHT_IN]
                before = next(r for r in trace if int(r["ms"]) == yellow - 100)
                speed = float(before["speed"])
                self.assertGreater(clearance(before), speed**2 / (2 * 5))
                self.assertLess(clearance(before), speed * duration / 1000)
                self.assertEqual(int(trace[-1]["limits"]), 0)
                self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)
                self.assertIsNotNone(entry(trace))
                if proceed:
                    # The front can cross one tick before the centre.
                    if entry(trace) >= red:
                        last = next(r for r in trace if int(r["ms"]) == red - 100)
                        self.assertLess(clearance(last), 0)
                else:
                    self.assertHeld(trace, release)
                    self.assertGreater(entry(trace), release)

    def test_unwarned_arrow_stop(self):
        # 黄がない、または表示時間0でも、同じ矢印の終了を予見して止まる。
        # An inactive yellow gives no warning. Keep looking through split
        # changes that continue to permit this movement.
        release = 40000
        for phases in (
                [(0, RIGHT, RED), (24800, RED, RED)],
                [(0, "2 13", RED), (24300, RIGHT, RED),
                 (24800, YELLOW, RED), (24800, RED, RED)],
                [(0, RIGHT, RED), (24800, THROUGH, RED)]):
            with self.subTest(phases=phases):
                right = simulate(phases + [(release, RIGHT, RED)])[TURN_IN]
                self.assertHeld(right, release, TURN_IN)
                self.assertGreater(entry(right), release)
                self.assertEqual(int(right[-1]["limits"]), 0)
                self.assertGreaterEqual(min(float(r["accel"]) for r in right), -5.000001)

    def test_unwarned_arrow_downstream(self):
        # 直近の二枝交差点の直進と、その先の右折を区別する。
        # The next junction is straight through, the downstream one is a right turn.
        release = 65000
        phases = [(0, RED, RIGHT), (24800, RED, RED), (release, RED, RIGHT)]
        trace, = simulate(phases, turn=False, splits_at=(22, 40), offset=0, goal=4).values()
        last = [r for r in trace if r["road"] == "000000000005"]
        self.assertHeld(last, release, "000000000005")
        self.assertGreater(entry(trace), release)
        self.assertEqual(int(trace[-1]["limits"]), 0)
        self.assertGreaterEqual(min(float(r["accel"]) for r in trace), -5.000001)

    def test_unwarned_arrow_clearance(self):
        # 車体前端が矢印中に進入済みなら、全赤中に後端まで抜ける。
        # A committed vehicle clears with its rear before opposing release.
        cutoff, release = 25500, 30500
        traces = simulate([(0, RIGHT, RED), (cutoff, RED, RED), (release, RED, GREEN)])
        right = traces[TURN_IN]
        before = next(r for r in right if int(r["ms"]) == cutoff - 100)
        self.assertEqual(before["road"], TURN_IN)
        self.assertLess(clearance(before), 0)
        self.assertGreaterEqual(entry(right), cutoff)
        cleared = next(int(r["ms"]) for r in right
                       if r["road"] == "000000000002" and float(r["x"]) >= float(r["length"]) / 2)
        self.assertLess(cleared, release)
        self.assertEqual(int(right[-1]["limits"]), 0)
        self.assertGreaterEqual(min(float(r["accel"]) for r in right), -5.000001)
        opposing = traces[STRAIGHT_IN]
        self.assertGreater(entry(opposing), release)
        self.assertTrue(all(r["road"] == STRAIGHT_IN and clearance(r) >= -1e-7
                            for r in opposing if int(r["ms"]) < release))

    def test_end_of_turn_arrow(self):
        paths = simulate([(0, RIGHT, RIGHT), (22000, YELLOW, YELLOW),
                          (25000, RED, RED), (40000, RIGHT, RIGHT)])
        right = paths[TURN_IN]
        self.assertHeld(paths[STRAIGHT_IN])
        self.assertHeld(right, 40000, TURN_IN)
        self.assertGreater(entry(right), 40000)
        self.assertEqual(int(right[-1]["limits"]), 0)

    def test_yellow_inheritance(self):
        for prior in (None, RED, RIGHT, THROUGH, GREEN):
            with self.subTest(prior=prior):
                phases = [] if prior is None else [(0, RED, prior)]
                phases += [(25000 if phases else 0, GREEN, YELLOW), (25100, RED, YELLOW)]
                trace = simulate(phases, turn=False)[STRAIGHT_IN]
                if prior in (THROUGH, GREEN):
                    self.assertIsNotNone(entry(trace))
                else:
                    self.assertHeld(trace)


if __name__ == "__main__":
    DRIVER = Path(sys.argv.pop(1)).resolve()
    unittest.main()
