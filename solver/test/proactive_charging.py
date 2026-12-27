"""Verify a departure choice and one safe review before the next turn."""
import csv
import re
import sys

from routing_fixture import simulate


def run(power_a, *extra, proactive=True):
    return simulate(sys.argv[1], monitor=False, ev_capacity_kwh=50, observe=True,
                    duration_ms=450000, vehicles=("1000,1,2,8-1,1,13",),
                    stations=(f"21,1,{power_a},ALLOW,0,0", "12,1,500,ALLOW,0,0"),
                    routing_params=("1,0,0,0,0,1,0,0",), preferred_ranks=("1,1",),
                    init=("CS_SEARCH_STRATEGY_ORDINAL=COST", "RECEIVE_WAITING_INFO_RATE=0",
                          f"FLAG_PROACTIVE_CHARGING={str(proactive).lower()}",
                          "CS_DEFER_POINTS=11", "EV_ROUTING_RESERVE_SOC=0.05", *extra))


def verify(result, expected):
    trip, = csv.reader(result.trip_bytes.decode().splitlines())
    assert trip[16] == expected, (trip, result.log[-1100:])
    record, = result.observations
    assert record["status"] == "exited" and record["actual_exit"] == "000002"
    assert record["requested_waypoints"] == "000013"
    assert record["goal_changes"] == record["prohibited_entries"] == "0", record
    return re.findall(r"CS decision veh \d+ requested_ms=(\d+) executed_ms=(\d+) reasons=(\d+)",
                      result.log)


if __name__ == "__main__":
    baseline = run(1, proactive=False)
    assert not verify(baseline, "") and "selected CS Veh:" not in baseline.log
    early = run(500)
    assert len(verify(early, "000021")) == 1 and "state=deferred" not in early.log
    for disable in ("CS_DEFER_MAX_MS=0", "FLAG_CHECK_EV_ROUTE_ENERGY=false"):
        immediate = run(1, disable)
        assert len(verify(immediate, "000012")) == 1 and "state=deferred" not in immediate.log
    for timeout in (1, 1800000):
        later = run(1, f"CS_DEFER_MAX_MS={timeout}", "CS_RESELECT_MIN_INTERVAL_MS=3600000")
        initial, review = verify(later, "000012")
        assert initial[0] == initial[1] and initial[2] == "1"
        assert review[2] == "16" and int(review[1]) > int(initial[1])
        assert int(review[0]) == min(int(initial[1]) + timeout, int(review[1]))
        assert later.log.count("selected CS Veh:") == 2
        assert later.log.count("state=committed") == later.log.count("state=deferred") == 1
        assert "next=000011" in later.log and "continuation=000012" in later.log
        assert f"commit_ms={review[1]}" in later.log
        actual, = re.findall(r"entered CS Veh: \d+ CS: 000012 time_ms: (\d+)", later.log)
        assert int(actual) > int(review[1]), actual
    simultaneous = run(1, "CS_DEFER_MAX_MS=1", "CS_RESELECT_MIN_INTERVAL_MS=3600000",
                       "CS_RESELECT_PERIOD_MS=5000", "FLAG_CS_RESELECT_ON_INFO=true",
                       "FLAG_DELAYED_CS_WAIT_INFO=true", "CS_WAIT_DELIVERY_DELAY_MS=1000",
                       "RECEIVE_WAITING_INFO_RATE=1", "CS_SEARCH_STRATEGY_RECV_INFO=COST")
    initial, review = verify(simultaneous, "000012")
    assert review[2] == "28" and int(review[0]) == int(initial[1]) + 1, (initial, review)
    assert simultaneous.log.count("selected CS Veh:") == 2

    # Separate the frozen estimate at departure from a newly priced action at Y.
    actions = ("FLAG_COMPARE_CHARGING_ACTIONS=true", "EV_ACTION_TERMINAL_SOC=0.8",
               "EV_ACTION_YEN_PER_SECOND=1")
    priced = run(1, *actions, "EV_ACTION_SHORTFALL_YEN_PER_KWH=1000")
    assert len(verify(priced, "000012")) == 2
    proposed = re.findall(r"charging action selected .*kind=local_fast station=000012 yen=(\S+)",
                          priced.log)
    committed = re.findall(r"charging action committed .*kind=local_fast station=000012 yen=(\S+)",
                           priced.log)
    assert len(proposed) == 2 and proposed[0] != proposed[1] and committed == proposed[1:]
    direct = run(1, *actions, "EV_ACTION_SHORTFALL_YEN_PER_KWH=0")
    assert len(verify(direct, "")) == 1 and "state=deferred" not in direct.log
    assert "kind=no_charge" in direct.log and "entered CS Veh:" not in direct.log
