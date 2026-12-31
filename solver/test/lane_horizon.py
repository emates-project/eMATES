"""Check that the optional lookahead prepares for a constrained turn safely."""

import csv
import itertools
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from lane_preparation import prepare


UPSTREAM = "000000000001"
DOWNSTREAM = "000001000002"


def dedicated(root, width, first_turn, branch):
    # Preserve lane order through A. Only lanes from first_turn (zero based)
    # to the right can turn at B. A branch adds a short pocket next to lane 1.
    n = width
    m = n + int(branch)
    (root / "network.txt").write_text(
        f"0,{n}{n},1\n1,{n}{n}{n}{n},0,2\n2,{m}{n}1111,1,4,3\n3,11,2\n4,11,2\n")
    through = [f"{base+i},{100-base+2*n-1-i}" for base in (0, 100) for i in range(n)]
    fork = ([f"{i},201" for i in range(m-1)] + [f"{i},101" for i in range(first_turn, m)]
            + ["100,201", "200,101"] + [f"{j},{m+i}" for i in range(n) for j in (100, 200)])
    (root / "intersection/000001.txt").write_text("\n".join(through) + "\n")
    (root / "intersection/000002.txt").write_text("\n".join(fork) + "\n")


def events(log, tag):
    return [dict(token.split("=", 1) for token in line.split()[1:])
            for line in log.splitlines() if line.startswith(tag + " ")]


class LaneHorizon(unittest.TestCase):
    def run_case(self, span=59, *, dynamic=True, speed=60, width=2, first_turn=1,
                 branch=False, family="2-1", goal=4, seed=1, demand=(1000,),
                 red=False, gap=None, intermediate=False, invalid=False, approach_fork=False,
                 approach_y=0, prefer_direct=False, extra_connectors=()):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            prepare(root, "right", span, family, 50, goal, False)
            dedicated(root, width, first_turn, branch)
            if extra_connectors:
                with (root / "intersection/000001.txt").open("a") as f:
                    f.writelines(f"{src},{dst}\n" for src, dst in extra_connectors)
            if approach_y:
                positions = root / "mapPosition.txt"
                positions.write_text(positions.read_text().replace("0,-400,0,0", f"0,-400,{approach_y},0"))
            if approach_fork:
                (root / "network.txt").write_text(
                    "0,11,1\n1,2122,0,2\n2,221111,1,4,3\n3,11,2\n4,11,2\n")
                (root / "intersection/000001.txt").write_text("0,103\n1,102\n100,2\n101,2\n")
            if intermediate:
                # A -> 5 -> B, retaining the same two parallel through lanes.
                (root / "network.txt").write_text(
                    "0,22,1\n1,2222,0,5\n2,221111,5,4,3\n3,11,2\n4,11,2\n5,2222,1,2\n")
                with (root / "mapPosition.txt").open("a") as positions:
                    positions.write("5,59,0,0\n")
                through = (root / "intersection/000001.txt").read_text()
                (root / "intersection/000005.txt").write_text(through)
                (root / "unsignalizedIntersection.txt").write_text("1\n2\n5\n")
            with (root / "init.txt").open("a") as f:
                f.write(f"SPEED_LIMIT_SECTION={speed}\nFLAG_TRACE_LANE_LOOKAHEAD=true\n")
                if approach_y:
                    f.write(f"SPEED_LIMIT_INTERSECTION={speed}\n")
                if dynamic:
                    f.write("FLAG_DYNAMIC_LANE_LOOKAHEAD=true\n")
                if prefer_direct:
                    f.write("FLAG_PREFER_DIRECT_TURN_LANES=true\n")
                if gap is not None:
                    f.write(f"LANE_LOOKAHEAD_GAP_SECONDS={gap}\n")
            (root / "fixedGenerateTable.txt").write_text(
                "".join(f"{ms},0,{goal},{family},0\n" for ms in demand))
            if red:
                (root / "unsignalizedIntersection.txt").write_text("1\n")
                signals = root / "signals"
                signals.mkdir()
                (signals / "000002.msf").write_text("0 86400000 180000 85000 95000\n")
                (signals / "000002.msa").write_text("2\n2 0 0 2 0 0 2 0 0\n1 0 0 2 0 0 2 0 0\n")
            # Independently observe the lanes near departure and just before A.
            (root / "trafficCounter.txt").write_text("1,0,1,5,10000\n2,0,1,-5,10000\n")
            args = [EXE, "-d", tmp + "/", "-r", str(seed), "-t", "175000", "-s", "-L",
                    "--output-monitor-d", "--no-output-monitor-s", "--no-generate-random-vehicle",
                    "--no-cache-routing-read", "--no-cache-routing-write"]
            if family == "8-1":
                args.append("--gen-ev")
            proc = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, errors="replace",
                                  env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
            if invalid:
                self.assertNotEqual(proc.returncode, 0)
                self.assertIn(f"LANE_LOOKAHEAD_GAP_SECONDS={gap}", proc.stdout)
                return
            self.assertEqual(proc.returncode, 0, proc.stdout[-1600:])
            result = root / "result"
            with (result / "routeObservations.csv").open(newline="") as f:
                rows = list(csv.DictReader(f))
            self.assertEqual(len(rows), len(demand))
            for row in rows:
                self.assertEqual((row["status"], row["actual_exit"]), ("exited", f"{goal:06d}"), row)
                for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                    self.assertEqual(row[key], "0", row)
            counters = []
            for site in (1, 2):
                lines = (result / "inst" / f"trcd{site:06d}.txt").read_text().splitlines()
                counters.append([line.split(",") for line in lines if line and not line.startswith("#")])
                self.assertEqual(len(counters[-1]), len(demand))
            plans = events(proc.stdout, "lane_lookahead")
            if dynamic:
                self.assertTrue(plans, proc.stdout[-1500:])
                if not intermediate:
                    self.assertEqual({(p["section"], p["depth"]) for p in plans}, {(DOWNSTREAM, "1")})
            shifts = events(proc.stdout, "lane_shift")
            self.assertNotIn("abort", [s["event"] for s in shifts])
            return plans, shifts, counters

    def check_shift(self, shifts, section):
        self.assertEqual([s["event"] for s in shifts], ["start", "finish"])
        self.assertEqual([s["section"] for s in shifts], [section, section])
        self.assertLess(float(shifts[0]["distance_m"]), float(shifts[1]["distance_m"]))

    def mandatory_turn(self, span, family, *, dynamic=True, side="right",
                       through=False, prohibited=False, impossible=False, strict=False):
        # Both approaches from 0 feed the lane that cannot turn at B.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            goal = 3 if through else 4
            prepare(root, side, span, family, 50, goal, True)
            if side == "left":
                (root / "intersection/000001.txt").write_text(
                    "0,102\n1,102\n100,3\n100,201\n101,2\n200,103\n")
            if prohibited:
                (root / "trafficControlIntersection.txt").write_text(f"1,2,3,-,{family}\n")
            with (root / "init.txt").open("a") as f:
                f.write("FLAG_TRACE_LANE_LOOKAHEAD=true\n"
                        f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n")
                if strict:
                    f.write("FLAG_STRICT_ROUTING=true\n")
                if impossible:
                    f.write("ERROR_VELOCITY=1\n")
            if impossible:
                # A later, unaffected trip must still finish after an isolated failure.
                with (root / "fixedGenerateTable.txt").open("a") as f:
                    f.write(f"45000,0,3,{family},0\n")
            args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "150000", "-s", "-L",
                    "--no-generate-random-vehicle", "--no-cache-routing-read",
                    "--no-cache-routing-write"]
            if family == "8-1":
                args.append("--gen-ev")
            run = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True, errors="replace",
                                 env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
            if strict:
                self.assertEqual(run.returncode, 1, run.stdout[-1600:])
                self.assertIn("ERROR: strict routing stopped:", run.stdout)
                self.assertIn("reason=mandatory_turn_unreachable", run.stdout)
                return
            self.assertEqual(run.returncode, 0, run.stdout[-1600:])
            self.assertNotIn("enters intersection while lane changing", run.stdout)
            with (root / "result/routeObservations.csv").open(newline="") as f:
                rows = sorted(csv.DictReader(f), key=lambda row: int(row["start_ms"]))
            self.assertEqual(len(rows), 2 if impossible else 1, rows)
            for row in rows:
                self.assertEqual(row["final_goal"], row["requested_goal"])
                for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                    self.assertEqual(row[key], "0", row)
            shifts = events(run.stdout, "lane_shift")
            if impossible:
                self.assertIn("reason=mandatory_turn_unreachable", run.stdout)
                self.assertEqual([r["status"] for r in rows], ["routing_failed", "exited"], rows)
                self.assertEqual([r["actual_exit"] for r in rows], ["", "000003"])
                self.assertEqual({s["event"] for s in shifts}, {"defer"})
            else:
                self.assertEqual((rows[0]["status"], rows[0]["actual_exit"]),
                                 ("exited", f"{goal:06d}"), rows)
                if through:
                    self.assertEqual(shifts, [])
                else:
                    self.check_shift(shifts, DOWNSTREAM)

    def test_mandatory_turn_before_terminal(self):
        for family, span in itertools.product(("2-1", "8-1"), (20, 30, 58)):
            with self.subTest(family=family, span=span):
                self.mandatory_turn(span, family)
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                self.mandatory_turn(20, family, through=True)
                self.mandatory_turn(30, family, prohibited=True)
                self.mandatory_turn(20, family, impossible=True)
                self.mandatory_turn(20, family, impossible=True, strict=True)

    def test_periodic_recovery_after_loss_of_side_lane(self):
        # The planned left at 2 needs a shift. Close to the end of this
        # skew approach the adjacent lane no longer overlaps the car's
        # position. The periodic refresh must still avoid terminal 3.
        # The right turn via 6, 7, 8 rejoins the original route at 4.
        for family, dynamic, blocked in itertools.product(("2-1", "8-1"), (False, True), (False, True)):
            with self.subTest(family=family, dynamic=dynamic, blocked=blocked), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                prepare(root, "left", 21.5, family, 50, 9, True)
                (root / "network.txt").write_text(
                    "0,22,1\n1,222211,0,2,5\n2,21111111,1,6,3,4\n3,11,2\n4,111111,2,8,9\n"
                    "5,11,1\n6,1111,2,7\n7,1111,6,8\n8,1111,7,4\n9,11,4\n")
                pos = root / "mapPosition.txt"
                pos.write_text(pos.read_text().replace("0,-400,0,0", "0,-400,300,0")
                               + "6,21.5,-300,0\n7,521.5,-300,0\n8,521.5,300,0\n9,21.5,600,0\n")
                (root / "unsignalizedIntersection.txt").write_text("1\n2\n4\n6\n7\n8\n")
                (root / "fixedGenerateTable.txt").write_text(f"6000,0,9,{family},0\n")
                (root / "intersection/000001.txt").write_text(
                    "0,102\n1,102\n100,3\n100,201\n101,2\n200,103\n")
                (root / "intersection/000002.txt").write_text(
                    "0,201\n1,101\n1,201\n100,2\n100,201\n100,301\n200,2\n200,101\n"
                    "200,301\n300,2\n300,101\n300,201\n0,301\n")
                if blocked:
                    (root / "trafficControlIntersection.txt").write_text(f"1,2,6,-,{family}\n")
                with (root / "init.txt").open("a") as f:
                    f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                            f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n")
                args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "300000", "-s", "-L",
                        "--no-generate-random-vehicle", "--no-cache-routing-read",
                        "--no-cache-routing-write"]
                if family == "8-1":
                    args.append("--gen-ev")
                run = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True, errors="replace",
                                     env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
                self.assertEqual(run.returncode, 0, run.stdout[-1600:])
                with (root / "result/routeObservations.csv").open(newline="") as f:
                    row, = csv.DictReader(f)
                self.assertEqual((row["requested_goal"], row["final_goal"]), ("000009", "000009"))
                for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                    self.assertEqual(row[key], "0", row)
                if blocked:
                    self.assertEqual((row["status"], row["actual_exit"]), ("routing_failed", ""), row)
                    self.assertIn("reason=mandatory_turn_unreachable", run.stdout)
                else:
                    self.assertEqual((row["status"], row["actual_exit"]), ("exited", "000009"), row)
                    self.assertIn("rerouting after passing intersection: 000002, next: 000006", run.stdout)

    def test_default_mandatory_turn(self):
        for side, family, span in itertools.product(("right", "left"), ("2-1", "8-1"),
                                                   (20, 30, 58)):
            with self.subTest(side=side, family=family, span=span):
                self.mandatory_turn(span, family, dynamic=False, side=side)
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                self.mandatory_turn(20, family, dynamic=False, through=True)
                self.mandatory_turn(20, family, dynamic=False, impossible=True)

    def test_short_approach_before_straight_connector(self):
        # At 1 both incoming lanes feed the same side of 1 -> 6. Junction
        # 6 preserves that lane. A legal change on 6 -> 2 still reaches 4.
        # With a 10 km/h lateral speed the 11.5 m approach is too short to
        # finish at road speed, although lookahead asks to prepare early.
        before, after = "000001000006", "000002000006"
        cases = ((20, 10, True, after), (20, 10, False, after),
                 (50, 10, True, before), (20, 45, True, before))
        for side, family, case in itertools.product(("left", "right"), ("2-1", "8-1"), cases):
            span, lateral, dynamic, expected = case
            with self.subTest(side=side, family=family, case=case), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                prepare(root, side, span + 63, family, 50, 4, True)
                net = root / "network.txt"
                network = net.read_text().replace("1,222211,0,2,5", "1,222211,0,6,5")
                net.write_text(network.replace("2,221111,1,", "2,221111,6,") + "6,2222,1,2\n")
                with (root / "mapPosition.txt").open("a") as f:
                    f.write(f"6,{span},0,0\n")
                if side == "left":
                    (root / "intersection/000001.txt").write_text(
                        "0,102\n1,102\n100,3\n100,201\n101,2\n200,103\n")
                (root / "intersection/000006.txt").write_text("0,103\n1,102\n100,3\n101,2\n")
                (root / "unsignalizedIntersection.txt").write_text("1\n2\n6\n")
                with (root / "init.txt").open("a") as f:
                    f.write("SPEED_LIMIT_SECTION=80\nSPEED_LIMIT_INTERSECTION=80\n"
                            f"ERROR_VELOCITY={lateral}\nFLAG_TRACE_LANE_LOOKAHEAD=true\n"
                            f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n")
                args = [EXE, "-d", tmp + "/", "-r", "1", "-t", "75000", "-s", "-m", "-g", "-L",
                        "--no-generate-random-vehicle", "--no-cache-routing-read", "--no-cache-routing-write"]
                if family == "8-1":
                    args.append("--gen-ev")
                proc = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, text=True, errors="replace",
                                      env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
                self.assertEqual(proc.returncode, 0, proc.stdout[-1600:])
                self.assertNotIn("enters intersection while lane changing", proc.stdout)
                shifts = events(proc.stdout, "lane_shift")
                denied = [s["section"] for s in shifts if s["event"] == "defer"]
                self.assertEqual(set(denied), {before} if dynamic and expected == after else set())
                self.check_shift([s for s in shifts if s["event"] != "defer"], expected)
                with (root / "result/routeObservations.csv").open(newline="") as f:
                    row, = csv.DictReader(f)
                self.assertEqual((row["status"], row["actual_exit"]), ("exited", "000004"))
                for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                    self.assertEqual(row[key], "0", row)

    def test_direct_entry_for_opposite_movements(self):
        # Each lane at A can feed either lane of A-B. At B the left lane
        # goes only straight to 3 and the right lane turns only to 4. Two
        # side-by-side vehicles cannot safely swap lanes once they leave A.
        for (family, seed), span, dynamic in itertools.product(
                (("2-1", 11), ("8-1", 1)), (59, 200), (False, True)):
            case = dict(family=family, span=span, dynamic=dynamic)
            with self.subTest(**case), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                prepare(root, "right", span, family, 50, 4, False)
                dedicated(root, 2, 1, False)
                (root / "intersection/000001.txt").write_text(
                    "0,102\n0,103\n1,102\n1,103\n100,3\n101,2\n")
                (root / "fixedGenerateTable.txt").write_text(
                    f"1000,0,3,{family},0\n1000,0,4,{family},0\n")
                with (root / "init.txt").open("a") as f:
                    f.write("SPEED_LIMIT_SECTION=60\nFLAG_TRACE_LANE_LOOKAHEAD=true\n"
                            f"FLAG_DYNAMIC_LANE_LOOKAHEAD={str(dynamic).lower()}\n")
                    if not dynamic:
                        f.write("FLAG_PREFER_DIRECT_TURN_LANES=true\n")
                (root / "trafficCounter.txt").write_text("1,0,1,-5,10000\n2,1,2,5,10000\n")
                args = [EXE, "-d", tmp + "/", "-r", str(seed), "-t", "175000", "-s", "-L",
                        "--output-monitor-d", "--no-output-monitor-s", "--no-generate-random-vehicle",
                        "--no-cache-routing-read", "--no-cache-routing-write"]
                if family == "8-1":
                    args.append("--gen-ev")
                proc = subprocess.run(args, cwd=root, timeout=60, stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, text=True, errors="replace",
                                      env=dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE"))
                self.assertEqual(proc.returncode, 0, proc.stdout[-1600:])
                self.assertNotIn("enters intersection while lane changing", proc.stdout)
                result = root / "result"
                with (result / "routeObservations.csv").open(newline="") as f:
                    rows = list(csv.DictReader(f))
                lanes = {"000003": "00030100", "000004": "00020101"}
                self.assertCountEqual([r["requested_goal"] for r in rows], lanes.keys())
                for row in rows:
                    goal = row["requested_goal"]
                    self.assertEqual((row["vehicle_type"], row["status"], row["final_goal"],
                                      row["actual_exit"]), (family, "exited", goal, goal), row)
                    for key in ("search_failures", "goal_changes", "relaxed_choices", "prohibited_entries"):
                        self.assertEqual(row[key], "0", row)
                self.assertEqual(events(proc.stdout, "lane_shift"), [])
                for site in (1, 2):
                    lines = (result / "inst" / f"trcd{site:06d}.txt").read_text().splitlines()
                    seen = [line.split(",") for line in lines if line and not line.startswith("#")]
                    self.assertCountEqual([s[2] for s in seen], [r["vehicle_id"] for r in rows])
                    if site == 1:
                        self.assertEqual(len({s[0] for s in seen}), 1)
                        self.assertEqual(len({s[1] for s in seen}), 2)
                    else:
                        self.assertEqual({s[2]: s[1] for s in seen},
                                         {r["vehicle_id"]: lanes[r["requested_goal"]] for r in rows})

    def test_no_direct_entry_from_current_lane(self):
        # A preserves lane order. The only legal connector from the
        # current lane must remain usable, followed by a change on A-B.
        for family, dynamic in itertools.product(("2-1", "8-1"), (False, True)):
            with self.subTest(family=family, dynamic=dynamic):
                _, shifts, _ = self.run_case(
                    200, family=family, seed=1, goal=4, dynamic=dynamic, prefer_direct=not dynamic)
                self.check_shift(shifts, DOWNSTREAM)

    def test_indirect_branches_keep_legacy_choice(self):
        # Both left-hand lanes offer two entries, neither directly serving
        # the turn. The third entry is reachable only from the right lane.
        for family in ("2-1", "8-1"):
            with self.subTest(family=family):
                case = dict(family=family, dynamic=False, span=300, width=3,
                            first_turn=2, extra_connectors=((0, 104), (1, 105)))
                baseline = self.run_case(**case)
                result = self.run_case(**case, prefer_direct=True)
                self.assertEqual(result, baseline)
                _, shifts, counters = result
                self.assertIn(counters[0][0][1], ("00050100", "00040101"))
                self.assertTrue(shifts)
                self.assertEqual({s["section"] for s in shifts}, {DOWNSTREAM})

    def test_fork_inside_approach(self):
        # The approach starts with a single lane. Its two continuations
        # through A lead to different dedicated movements at B.
        for family, goal in itertools.product(("2-1", "8-1"), (3, 4)):
            with self.subTest(family=family, goal=goal):
                _, shifts, counters = self.run_case(200, family=family, goal=goal, approach_fork=True)
                self.assertEqual(counters[0][0][1], "00019000")
                self.assertEqual(counters[1][0][1], "90000100" if goal == 3 else "90000101")
                self.assertEqual(shifts, [])

    def test_side_lane_opens_after_entry(self):
        # The bend at A puts the entry point just before the first overlap
        # with the right lane. No new intersection or lane boundary is crossed
        # when the right lane becomes available. Waiting for a periodic tick
        # either misses B (100 m) or leaves too little space to shift (115 m).
        # Mirror the shift with an approach from the opposite side. Seed 2
        # enters the right lane and needs the left lane for the through exit.
        cases = ((100, 6000, -110, 1, 4), (115, 6000, -110, 1, 4),
                 (150, 1000, -110, 1, 4), (100, 6000, 160, 2, 3))
        for family, dynamic, case in itertools.product(("2-1", "8-1"), (False, True), cases):
            span, release, approach_y, seed, goal = case
            with self.subTest(family=family, dynamic=dynamic, case=case):
                plans, shifts, counters = self.run_case(
                    span, family=family, speed=80, approach_y=approach_y, seed=seed,
                    goal=goal, demand=(release,), dynamic=dynamic)
                self.assertEqual(bool(plans), dynamic)
                self.assertEqual(counters[1][0][1], "00030100" if goal == 4 else "00020101")
                self.check_shift(shifts, DOWNSTREAM)
                self.assertGreater(float(shifts[0]["distance_m"]), 0)
                self.assertLess(float(shifts[0]["distance_m"]), 5)

    def test_opening_with_reachable_exit(self):
        # A new neighbor does not require a shift if our exit is reachable.
        for dynamic, (seed, goal) in itertools.product((False, True), ((1, 3), (2, 4))):
            with self.subTest(dynamic=dynamic, seed=seed, goal=goal):
                _, shifts, _ = self.run_case(
                    100, speed=80, approach_y=-110, seed=seed, goal=goal,
                    demand=(6000,), dynamic=dynamic)
                self.assertEqual(shifts, [])

    def test_legacy_boundary(self):
        for span, family, goal in itertools.product((58, 59), ("2-1", "8-1"), (3, 4)):
            with self.subTest(span=span, family=family, goal=goal):
                # Start on the wrong side for the requested movement.
                options = dict(family=family, goal=goal, seed=1 if goal == 4 else 2)
                _, old, _ = self.run_case(span, dynamic=False, **options)
                self.check_shift(old, UPSTREAM if span == 58 else DOWNSTREAM)
                plans, new, _ = self.run_case(span, **options)
                self.assertEqual(plans[0]["reason"], "short")
                self.assertAlmostEqual(float(plans[0]["available_m"]), span - 8.5, places=1)
                self.check_shift(new, UPSTREAM)

    def test_distance_and_gap(self):
        # All four lanes connect through A. Vary the number of shifts needed
        # from the outermost lane at B without changing the road geometry.
        for speed in (30, 60):
            distances = []
            for count in range(4):
                with self.subTest(speed=speed, count=count):
                    plans, shifts, _ = self.run_case(width=4, first_turn=count, speed=speed)
                    p = plans[0]
                    self.assertEqual(int(p["changes"]), count, p)
                    distances.append(float(p["required_m"]))
                    if not count:
                        self.assertEqual(shifts, [])
            self.assertEqual(distances[0], 0)
            self.assertTrue(all(x < y for x, y in zip(distances, distances[1:])), distances)
        slow, shifts, _ = self.run_case(speed=30)
        self.check_shift(shifts, DOWNSTREAM)
        fast, shifts, _ = self.run_case()
        self.check_shift(shifts, UPSTREAM)
        self.assertLess(float(slow[0]["required_m"]), float(fast[0]["required_m"]))
        gap, shifts, _ = self.run_case(100, gap=5)
        self.assertEqual(gap[0]["reason"], "short")
        self.check_shift(shifts, UPSTREAM)

    def test_invalid_gap(self):
        self.run_case(gap=-1, invalid=True)

    def test_branch(self):
        # The turn pocket appears partway through A-B. The branch is a
        # longitudinal continuation of lane 1, not a second lateral move.
        # The 30 m pocket itself is too short for a late lateral move.
        plans, shifts, _ = self.run_case(100, branch=True, first_turn=2)
        self.assertEqual(int(plans[0]["changes"]), 1)
        self.assertLess(float(plans[0]["available_m"]), float(plans[0]["required_m"]))
        self.check_shift(shifts, UPSTREAM)

    def test_two_sections(self):
        plans, shifts, _ = self.run_case(118, intermediate=True)
        short = {(p["section"], p["depth"]) for p in plans if p["reason"] == "short"}
        self.assertIn(("000002000005", "2"), short)
        self.assertIn(("000001000005", "1"), short)
        self.check_shift(shifts, UPSTREAM)

    def test_queue(self):
        free, shifts, _ = self.run_case(100)
        self.assertEqual(free[0]["reason"], "enough")
        self.check_shift(shifts, DOWNSTREAM)
        plans, _, _ = self.run_case(100, demand=range(1000, 38500, 2500), red=True)
        self.assertIn("queue", {p["reason"] for p in plans})

    def test_gap_acceptance(self):
        # Two simultaneous releases occupy both lanes at identical speed.
        # The second vehicle has to wait before moving into the occupied lane.
        _, shifts, counters = self.run_case(demand=(1000, 1000), red=True)
        self.assertEqual(len({r[1] for r in counters[0]}), 2)
        self.assertEqual(len({r[0] for r in counters[0]}), 1)
        self.assertEqual(len({r[1] for r in counters[1]}), 1)
        self.assertGreater(int(counters[1][1][0]) - int(counters[1][0][0]), 1000)
        self.check_shift(shifts, UPSTREAM)
        self.assertEqual(shifts[0]["vehicle"], counters[1][1][2])


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
