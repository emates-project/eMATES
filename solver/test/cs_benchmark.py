"""Reproducible per-candidate CS search benchmark and comparison for routing changes."""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile


STRATEGIES = ("COST", "SUM_COST", "WAITING_SUM_COST")


def scenario(folder, count, inactive=False):
    folder.mkdir()

    def write(name, lines):
        (folder / (name + ".txt")).write_text("\n".join(lines) + "\n")

    stations = list(range(100, 100 + count))
    nodes = [1, 10, *stations, 2000, 2]
    write("network", ["1,11,10",
                      *(f"{b},1111,{a},{c}" for a, b, c in zip(nodes, nodes[1:], nodes[2:])),
                      "2,11,2000"])
    write("mapPosition", [f"{n},{100*i},0,0" for i, n in enumerate(nodes)])
    write("unsignalizedIntersection", map(str, nodes[1:-1]))
    write("init", ["NUM_THREAD=1", "RECEIVE_WAITING_INFO_RATE=0",
                   f"RESULT_RUN_INFO_FILE={os.devnull}", "FLAG_OUTPUT_ROUTE_OBSERVATIONS=true",
                   "FLAG_OUTPUT_EV_VISITS=true"])
    write("vehicleFamily", ["8-1,4.4,1.83,1.315,1500,3,-5,1,0.5,0,50,2.2,0.3,0.01,0.9,8"])
    write("fixedGenerateTable", ["1000,1,2,8-1,1,2000"])
    write("vehicleRoutingParam", ["1,0,0,0,0,1,1,2"])
    write("vehicleRoutingPrefRank", ["1,1"])
    write("csList", [f"{n},1,{0 if inactive and n == stations[-1] else 500},ALLOW,2,0"
                     for n in stations])
    (folder / "cache").mkdir()


def read_rows(file):
    with file.open(newline="") as stream:
        return list(csv.DictReader(stream))


def execute(driver, folder, strategy, mode, repeats, cache=None, end=2000, share=True):
    path = folder / "cache" / "route.txt"
    if cache is not None:
        path.write_bytes(cache)
    env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE",
               EMATES_CS_TRACE=mode, EMATES_STRATEGY=strategy, EMATES_REPEATS=str(repeats),
               EMATES_SHARE_ARRIVALS=str(int(share)))
    run = subprocess.run(
        [driver, "-d", str(folder) + "/", "-t", str(end), "-r", "1", "-c", "1",
         "-s", "-m", "-L", "--gen-ev", "--no-generate-random-vehicle",
         "--cache-routing-write", "--cache-routing-read" if cache else "--no-cache-routing-read",
         "--cache-routing-probability", "1" if cache else "0"],
        cwd=folder, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, timeout=120)
    if run.returncode:
        raise RuntimeError(str(folder) + "\n" + run.stdout[-1600:])
    result = folder / "result"
    evidence = [p.read_bytes() for p in (result / "vehicleTrip.txt", result / "evVisits.csv",
                                         result / "routeObservations.csv", path)]
    evidence.append([line for line in run.stdout.splitlines()
                     if line.startswith(("CHECK ", "search CS ", "selected CS ", "rejected CS ",
                                         "CS decision ", "CS plan "))])
    (folder / "selection.log").write_text("\n".join(evidence[-1]) + "\n")
    assert sum(line.startswith("CHECK ") for line in evidence[-1]) == repeats
    return evidence


def check_rows(folder, count, repeats, strategy, cache, inactive, arrival=False, energy=True,
               share=True):
    decisions = read_rows(folder / "decisions.csv")
    candidates = read_rows(folder / "candidates.csv")
    assert len(decisions) == repeats and len(candidates) == repeats * (count + 1)
    for i, d in enumerate(decisions, 1):
        assert d["strategy"] == strategy and int(d["decision"]) == i
        assert d["time_ms"] == d["info_ms"] == "1200" and d["remaining_via"] == "002000", d
        assert d["committed"] == "1" and d["vehicle_draws"] == "0", d
        assert int(d["generation_searches"]) > 0 and (int(d["generation_hits"]) > 0) == cache, d
        # Counters may decrease as trials share work. The OD and trial caches are distinct.
        assert 0 < int(d["trials"]) <= count + 1 - int(inactive) and int(d["cache_hits"]) == 0, d
        assert int(d["legs"]) > 0 and int(d["expansions"]) > 0, d
        assert int(d["queue_pops"]) >= int(d["expansion_requests"]) == (
            int(d["expansions"]) + int(d["reused_expansions"])), d
        assert (int(d["reused_expansions"]) > 0) == (share and count > 1 and not inactive), d
        assert int(d["link_costs"]) > 0, d
        rows = candidates[(i-1)*(count+1):i*(count+1)]
        assert all(int(row["decision"]) == i for row in rows)
        assert sum(row["kind"] == "direct" for row in rows) == 1
        assert [(r["id"], r["rank"], r["committed"]) for r in rows if r["selected"] == "1"] == [
            (d["selected"], "1", "1")]
        feasible = [row for row in rows if row["status"] == "feasible"]
        assert len(feasible) == count + 1 - int(inactive), rows[-1]
        totals = [float(r["total"]) for r in feasible]
        assert totals == sorted(totals)
        fast = [float(r["total"]) for r in feasible if r["kind"] == "station"]
        cutoff = fast[min(2, len(fast)) - 1]
        for rank, row in enumerate(feasible, 1):
            assert int(row["rank"]) == rank and row["vehicle_id"] == d["vehicle_id"]
            scope = "target" if strategy == "COST" else "goal"
            assert row["route_term"] == row[scope + "_cost"]
            assert float(row["wait_term"]) == 2 * float(row["wait_s"])
            assert float(row["service_term"]) == float(row["service_s"])
            station = row["kind"] == "station"
            assert int(row["finalist"]) == int(not station or float(row["total"]) <= cutoff)
            assert row["road_found"] == "1" and int(row["energy_checked"]) == int(energy)
            assert row["delta_status"] == "available" and abs(float(row["delta_road"])) < 1e-7
            seconds = None
            if energy:
                assert float(row["arrival_ms"]) >= float(d["time_ms"])
                assert 0 < float(row["arrival_j"]) < 25 * 3600000
                target = 40 * 3600000 if station else float(row["arrival_j"])
                seconds = (target - float(row["arrival_j"])) / 500000
                wait = 7.2 if row["id"] == "000100" else 0
                assert math.isclose(float(row["forecast_service_s"]), seconds)
                assert math.isclose(float(row["forecast_wait_s"]), wait)
                assert math.isclose(float(row["departure_ms"]),
                                    float(row["arrival_ms"]) + 1000 * (seconds + wait))
                assert float(row["departure_j"]) == target
            else:
                assert all(not row[key] for key in ("arrival_ms", "arrival_j", "departure_ms"))
            expected = seconds if arrival and seconds is not None else (108 if station else 0)
            assert math.isclose(float(row["service_s"]), expected)
            queued = row["id"] == "000100" and strategy == "WAITING_SUM_COST"
            assert math.isclose(float(row["wait_s"]), 7.2 if queued else 0)
            assert float(row["price_term"]) == float(row["tariff"] or 0)
            assert float(row["goal_pass_cost"]) == 2 * int(row["goal_passes"])
            assert float(row["target_pass_cost"]) == 2 * int(row["target_passes"])
            assert math.isclose(float(row["total"]), sum(float(row[k + "_term"])
                                for k in ("route", "service", "wait", "price")))
            if "path" in row:
                nodes = row["path"].split("|")
                assert nodes == [d["from"], d["to"], *(f"{100+j:06d}" for j in range(count)),
                                 d["remaining_via"], "000002"]
                if energy:
                    assert row["approach"] == nodes[nodes.index(row["id"]) - 1]
        if inactive:
            assert rows[-1]["status"] == "unavailable"
            assert rows[-1]["finalist"] == rows[-1]["road_found"] == "0"
            assert all(not rows[-1][key] for key in ("rank", "total", "service_s", "tariff"))
    return decisions, candidates


def project(rows, excluded):
    return [{k: v for k, v in row.items() if k not in excluded} for row in rows]


def branched_arrivals(driver, output):
    # Stations A and B split after 1-7-8-10. Station C is disconnected.
    for stochastic in (False, True):
        runs = []
        for share in (False, True):
            folder = output / f"branches-{int(stochastic)}-{int(share)}"
            scenario(folder, 3)

            def write(name, *lines):
                (folder / (name + ".txt")).write_text("\n".join(lines) + "\n")

            write("network", "1,11,7", "7,1111,1,8", "8,1111,7,10", "10,111111,8,11,21",
                  "11,1111,10,12", "12,1111,11,14", "14,1111,12,13", "13,111111,14,2,22",
                  "21,1111,10,22", "22,1111,21,13", "2,11,13",
                  "3,11,100", "100,1111,3,4", "4,11,100")
            write("mapPosition", "1,-600,0,0", "7,-400,0,0", "8,-200,0,0", "10,0,0,0",
                  "11,200,0,0", "12,400,0,0", "14,600,0,0", "13,800,0,0", "21,200,200,0",
                  "22,600,200,0", "2,1100,0,0", "3,0,500,0", "100,100,500,0", "4,200,500,0")
            write("unsignalizedIntersection", "7", "8", "10", "11", "12", "14", "13", "21", "22", "100")
            write("fixedGenerateTable", "1000,1,2,8-1,0")
            write("csList", "12,1,500", "21,1,500", "100,1,500")
            if stochastic:
                write("vehicleRoutingProbability", "10,21,0.5,8-1")
            evidence = execute(driver, folder, "SUM_COST", "paths", 1, share=share)
            decision, = read_rows(folder / "decisions.csv")
            stations = {row["id"]: row for row in read_rows(folder / "candidates.csv")}
            runs.append((decision, stations, evidence))
        old, current = (run[0] for run in runs)
        assert runs[0][1:] == runs[1][1:], (stochastic, "paths, costs, RNG, cache or output")
        assert old["reused_expansions"] == "0" and int(current["reused_expansions"]) > 0
        assert old["queue_pops"] == current["queue_pops"]
        assert old["expansions"] == current["expansion_requests"]
        assert int(current["expansions"]) < int(old["expansions"])
        assert int(current["link_costs"]) < int(old["link_costs"])
        assert stations["000100"]["status"] == "no_route" and not stations["000100"]["path"]
        assert stations["000100"]["road_found"] == stations["000100"]["finalist"] == "0"
        if not stochastic:
            for station, incoming in (("000012", "000011"), ("000021", "000010")):
                row = stations[station]
                path = row["path"].split("|")
                assert row["status"] == "feasible" and float(row["target_cost"]) > 0
                assert path[path.index(station)-1] == incoming, row
                assert row["approach"] == incoming and row["finalist"] == "1"
                assert float(row["arrival_j"]) > 0 and float(row["departure_j"]) > float(row["arrival_j"])


def battery_arrivals(driver, output):
    # The faster 2-4-5-3 reaches station 6. Only the slower 2-3 reaches 19.
    # Reuse the #57 network with both stations available in the same decision.
    from charging_feasibility import prepare_case, two_roads
    runs = []
    for share in (False, True):
        folder = output / f"reserve-{int(share)}"
        folder.mkdir()
        (folder / "cache").mkdir()
        write = prepare_case(folder, 0.52, "FLAG_OUTPUT_EV_VISITS=true",
                             "RECEIVE_WAITING_INFO_RATE=0", f"RESULT_RUN_INFO_FILE={os.devnull}")
        two_roads(write, "0,1,0,0,0,0,0", station=True, shared_approach=True)
        write("fixedGenerateTable", "1000,0,10,8-1,0")
        write("csList", "19,2,60,ALLOW,0,0", "6,2,60,ALLOW,0,0")
        write("vehicleRoutingPrefRank", "1,1")
        evidence = execute(driver, folder, "COST", "paths", 1, share=share)
        decision, = read_rows(folder / "decisions.csv")
        assert (int(decision["reused_expansions"]) > 0) == share
        stations = {row["id"]: row for row in read_rows(folder / "candidates.csv")}
        runs.append((stations, evidence))
    assert runs[0] == runs[1]
    fast, slow = stations["000006"], stations["000019"]
    assert fast["status"] == "feasible" and "000002|000004|000005|000003" in fast["path"]
    assert slow["status"] == "feasible" and slow["alternative"] == "found"
    assert "000002|000003|000006|000019" in slow["path"]
    assert stations["000010"]["status"] == "battery_infeasible"
    assert slow["approach"] == "000006" and 0 < float(slow["arrival_j"]) < float(slow["departure_j"])
    assert fast["delta_status"] == slow["delta_status"] == "no_direct"
    assert stations["000010"]["road_found"] == stations["000010"]["energy_checked"] == "1"
    assert stations["000010"]["finalist"] == "0"


def wait_information(driver, output):
    # The synthetic occupant gives the first station a live wait of 7.2 seconds.
    # Even a delayed report that will arrive en route is hidden at the decision.
    for rate, delay, status, wait in ((1, 0, "delivered", 7.2),
                                      (0, 0, "uninformed", 5),
                                      (1, 5000, "pending", 5)):
        for energy in (False, True):
            folder = output / f"wait-{status}-{energy}"
            scenario(folder, 2)
            init = folder / "init.txt"
            init.write_text(init.read_text().replace("RECEIVE_WAITING_INFO_RATE=0",
                            f"RECEIVE_WAITING_INFO_RATE={rate}")
                            + "FLAG_DELAYED_CS_WAIT_INFO=true\nCS_WAIT_FALLBACK_SECONDS=5\n"
                            + f"CS_WAIT_DELIVERY_DELAY_MS={delay}\n"
                            + f"FLAG_CHECK_EV_ROUTE_ENERGY={str(energy).lower()}\n")
            execute(driver, folder, "WAITING_SUM_COST", "paths", 2)
            rows = [r for r in read_rows(folder / "candidates.csv") if r["id"] == "000100"]
            assert len(rows) == 2
            for row in rows:
                assert math.isclose(float(row["wait_s"]), wait)
                assert math.isclose(float(row["wait_term"]), wait * 2)
                if energy:
                    assert row["report_state"] == status
                    expected = "1200" if status == "delivered" else ""
                    assert row["observed_ms"] == row["delivered_ms"] == expected
                    assert math.isclose(float(row["forecast_wait_s"]), wait)
                    assert math.isclose(float(row["departure_ms"]), float(row["arrival_ms"])
                                        + 1000 * (float(row["forecast_service_s"]) + wait))


def quantities(driver, output):
    # Planned arrival and the actual battery after the final approach can differ.
    for budget in (0, 3):
        folder = output / f"quantity-{budget}"
        scenario(folder, 1)
        with (folder / "init.txt").open("a") as init:
            init.write("FLAG_SELECT_CS_QUANTITY=true\nCS_QUANTITY_PRICE_PER_KWH=1\n"
                       "CS_QUANTITY_TARGET_SOC=0.6\n"
                       f"CS_QUANTITY_BUDGET_YEN={budget}\n")
        (folder / "csList.txt").write_text("100,1,500,ALLOW,2,0,BATTERY,0.8\n")
        execute(driver, folder, "COST", "paths", 1, end=300000)
        rows = read_rows(folder / "candidates.csv")
        fast, = [r for r in rows if r["kind"] == "station"]
        assert fast["selected"] == fast["committed"] == "1" and len(rows) == 2
        expected = 30 - float(fast["arrival_j"]) / 3600000
        if budget:
            expected = min(expected, budget * .8)
        assert math.isclose(float(fast["request_kwh"]), expected)
        assert math.isclose(float(fast["service_s"]), expected * 3600 / 500)
        assert math.isclose(float(fast["forecast_billed_kwh"]), expected / .8)
        assert math.isclose(float(fast["payment_yen"]), expected / .8)
        assert float(fast["price_term"]) == float(fast["payment_yen"])
        assert float(fast["later_payment_yen"]) == 0
        visit, = read_rows(folder / "result" / "evVisits.csv")
        assert visit["state"] == "restarted" and visit["stop_reason"] in ("target", "budget")
        gain = (float(visit["charge_end_soc"]) - float(visit["entry_soc"])) * 50
        assert math.isclose(float(visit["planned_kwh"]), expected)
        assert math.isclose(float(visit["accepted_kwh"]), gain)
        assert math.isclose(float(visit["billed_kwh"]), gain / .8)
        assert math.isclose(float(visit["payment_yen"]), gain / .8)
        if budget:
            assert gain <= budget * .8 + 1e-9
            assert float(visit["payment_yen"]) <= budget
        else:
            assert math.isclose(float(visit["charge_end_soc"]), .6)
            assert float(visit["shortfall_kwh"]) < 1e-9

    # An explicit future charger replaces the flat later price. The forecast must
    # start from the chosen 30 kWh departure, not a full battery or 80% default.
    folder = output / "quantity-external"
    scenario(folder, 1)
    with (folder / "init.txt").open("a") as init:
        init.write("FLAG_SELECT_CS_QUANTITY=true\nCS_QUANTITY_PRICE_PER_KWH=1\n"
                   "CS_QUANTITY_TARGET_SOC=0.6\nCS_QUANTITY_LATER_PRICE_PER_KWH=999\n"
                   "FLAG_USE_EV_EXTERNAL_CS=true\n")
    (folder / "evExternalCS.txt").write_text(
        "2,2000,DEFAULT,0,86400000,A,OPEN,60,2,10,3600,40,500:40:1,500:40:1\n")
    execute(driver, folder, "COST", "paths", 1, end=300000)
    fast, = [r for r in read_rows(folder / "candidates.csv") if r["kind"] == "station"]
    assert fast["selected"] == "1" and float(fast["departure_j"]) == 30 * 3600000
    assert 24 < float(fast["later_payment_yen"]) < 25
    assert math.isclose(float(fast["price_term"]), float(fast["payment_yen"])
                        + float(fast["later_payment_yen"]))


def benchmark(args, output):
    quantities(args.driver, output)
    wait_information(args.driver, output)
    branched_arrivals(args.driver, output)
    battery_arrivals(args.driver, output)
    summary = []
    for count in (1, 10, 100):
        for strategy in STRATEGIES:
            cache = None
            for warm in (False, True):
                label = f"{count}-{strategy}-{'warm' if warm else 'cold'}"
                off, recorded = None, {}
                for mode in ("off", "costs", "paths", "individual"):
                    folder = output / f"{label}-{mode}"
                    scenario(folder, count)
                    shared = mode != "individual"
                    trace = mode if shared else "paths"
                    proof = execute(args.driver, folder, strategy, trace, args.repeats, cache,
                                    share=shared)
                    if mode == "off":
                        off = proof
                        assert not (folder / "candidates.csv").exists()
                        continue
                    assert proof == off, (label, mode, "trip, cache, RNG or stdout changed")
                    decisions, candidates = check_rows(folder, count, args.repeats,
                                                        strategy, warm, False, share=shared)
                    assert ("path" in candidates[0]) == (trace == "paths")
                    recorded[mode] = (project(decisions, {"generation_ns", "selection_ns", "logging_ns",
                                                          "peak_rss_kib"}),
                                      project(candidates, {"path"}))
                    if not shared:
                        # Compare every visit, score, path and cutoff member before sampling.
                        assert candidates == read_rows(output / f"{label}-paths" / "candidates.csv")
                        assert all(d["expansions"] == ref["expansion_requests"]
                                   for d, ref in zip(decisions, recorded["paths"][0]))
                    elif args.compare:
                        old = args.compare / folder.name
                        reference = read_rows(old / "candidates.csv")
                        # #71 snapshots predate visit forecasts and top-k columns.
                        extra = set(candidates[0]) - set(reference[0])
                        assert project(candidates, extra) == reference, (label, mode)
                        # Work and timing may change, decisions and samples may not.
                        previous = read_rows(old / "decisions.csv")
                        assert len(previous) == len(decisions)
                        for d, prev in zip(decisions, previous):
                            for key in ("selected", "committed", "road_draws", "vehicle_draws"):
                                assert d[key] == prev[key], (label, key)
                        assert (folder / "selection.log").read_bytes() == (old / "selection.log").read_bytes()
                    samples = sorted(int(d["selection_ns"]) for d in decisions)
                    summary.append([count, strategy, int(warm), mode, args.repeats,
                                    *(decisions[0][k] for k in ("generation_hits", "searches", "trials",
                                                                "legs", "cache_hits", "expansions",
                                                                "link_costs", "generation_ns")),
                                    min(samples), statistics.median(samples),
                                    samples[math.ceil(.95 * len(samples))-1], max(samples),
                                    statistics.median(int(d["logging_ns"]) for d in decisions),
                                    decisions[-1]["peak_rss_kib"], decisions[0]["queue_pops"],
                                    decisions[0]["reused_expansions"], decisions[0]["expansion_requests"]])
                assert recorded["costs"] == recorded["paths"], label
                cache = off[3]
                assert cache, label
                print(label, "costs/paths match", flush=True)

    with (output / "summary.csv").open("w", newline="") as stream:
        table = csv.writer(stream)
        table.writerow(("stations", "strategy", "warm", "mode", "repeats", "generation_hits",
                        "searches", "trials", "legs", "cache_hits", "expansions", "link_costs",
                        "generation_ns", "min_ns", "median_ns", "p95_ns", "max_ns", "median_logging_ns",
                        "peak_rss_kib", "queue_pops", "reused_expansions", "expansion_requests"))
        table.writerows(summary)

    unavailable = output / "unavailable"
    scenario(unavailable, 2, inactive=True)
    execute(args.driver, unavailable, "COST", "costs", 1)
    check_rows(unavailable, 2, 1, "COST", False, True)

    for energy in (False, True):
        arrival = output / ("arrival-" + str(energy))
        scenario(arrival, 10)
        with (arrival / "init.txt").open("a") as init:
            init.write("FLAG_SCORE_CS_AT_ARRIVAL=true\n")
            init.write("FLAG_CHECK_EV_ROUTE_ENERGY=" + str(energy).lower() + "\n")
        execute(args.driver, arrival, "WAITING_SUM_COST", "paths", 2)
        check_rows(arrival, 10, 2, "WAITING_SUM_COST", False, False, arrival=True, energy=energy)

    # The selected target and a real charging admission are different observations.
    for strategy, charged in (("COST", True), ("SUM_COST", False)):
        folder = output / ("complete-" + strategy)
        scenario(folder, 1)
        execute(args.driver, folder, strategy, "paths", 1, end=300000)
        result = folder / "result"
        visit, = read_rows(result / "evVisits.csv")
        assert (visit["state"] == "restarted") == charged, visit
        obs, = read_rows(result / "routeObservations.csv")
        assert obs["status"] == "exited" and obs["actual_exit"] == "000002", obs


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("--repeats", type=int, default=2)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--compare", type=Path, help="Previous output with the same repetition count")
    args = parser.parse_args()
    if args.repeats < 1 or not __debug__:
        parser.error("use positive repeats and enable Python assertions")
    args.driver = args.driver.resolve()
    with tempfile.TemporaryDirectory() as temporary:
        root = (args.output or Path(temporary) / "run").resolve()
        root.mkdir()
        flags = args.driver.parent / "CMakeFiles" / "cs-benchmark-driver.dir" / "flags.make"
        build = [s for s in flags.read_text().splitlines()
                 if s.startswith(("CXX_DEFINES =", "CXX_FLAGS ="))] if flags.exists() else []
        for compiler in args.driver.parent.parent.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"):
            build.extend(line for line in compiler.read_text().splitlines() if line.startswith(
                ("set(CMAKE_CXX_COMPILER_ID ", "set(CMAKE_CXX_COMPILER_VERSION ")))
        (root / "build.json").write_text(json.dumps({
            "platform": platform.platform(), "build": build, "repeats": args.repeats,
            "threads": 1, "seed": 1, "time_ms": 1200,
        }, indent=2) + "\n")
        benchmark(args, root)
