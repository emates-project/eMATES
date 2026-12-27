"""Cross a 30-minute deadline with a delivery and a deferred decision."""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

from cs_benchmark import scenario


def run(driver, extra=(), invalid=False, gated=True, switching=False, opportunity=""):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / "charging"
        scenario(folder, 2)
        env = dict(os.environ, OMP_NUM_THREADS="1", OMP_WAIT_POLICY="PASSIVE")
        if opportunity:
            positions = folder / "mapPosition.txt"
            positions.write_text(positions.read_text().replace("101,300,0,0", "101,2000,0,0")
                                 .replace("2000,400,0,0", "2000,2100,0,0")
                                 .replace("2,500,0,0", "2,7000,0,0"))
            (folder / "vehicleRoutingParam.txt").write_text("0.25,0,0,0,0,1,0,0\n")
            env["EMATES_TEST_OPPORTUNITY"] = opportunity
        with (folder / "init.txt").open("a") as stream:
            stream.write("\n".join(("CS_RESELECT_PERIOD_MS=1800000",
                                    "CS_RESELECT_MIN_INTERVAL_MS=120000",
                                    f"FLAG_GATE_CS_RESELECTION={str(gated).lower()}",
                                    "FLAG_CS_RESELECT_ON_INFO=true",
                                    "FLAG_DELAYED_CS_WAIT_INFO=true",
                                    "CS_WAIT_DELIVERY_DELAY_MS=1000",
                                    "CS_WAIT_MAX_AGE_MS=30000",
                                    "RECEIVE_WAITING_INFO_RATE=1", *extra)) + "\n")
        result = subprocess.run(
            [driver, "-d", str(folder) + "/", "-t", "7200000", "-r", "1", "-c", "1",
             "-s", "-m", "-L", "--gen-ev", "--no-generate-random-vehicle",
             "--no-cache-routing-write", "--no-cache-routing-read"],
            cwd=folder, env=env,
            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        if invalid:
            assert result.returncode and extra[-1].split("=")[0] in result.stdout
            return
        assert result.returncode == 0, result.stdout[-1800:]
        if opportunity:
            assert ("state=deferred" in result.stdout) == (opportunity != "early")
            assert ("state=failed" in result.stdout) == (opportunity == "closed")
            if opportunity == "reserve":
                assert "executed_ms=1250 reasons=64" in result.stdout
            if opportunity == "closed":
                assert "state=failed decision_ms=1250 target=- reason=unavailable" in result.stdout
                assert "CS 000002 reason=battery_infeasible" in result.stdout
            return
        if switching:
            assert result.stdout.count("selected CS Veh:") == 8
            return
        decisions = re.findall(
            r"CS decision veh \d+ requested_ms=(\d+) executed_ms=(\d+) reasons=(\d+)", result.stdout)
        if not gated:
            assert decisions == [("1200", "1200", "1"), ("1799900", "1799900", "2")], decisions
            return
        assert decisions == [("1200", "1200", "1"), ("1800000", "1812000", "28"),
                             ("1813000", "1813000", "40")], decisions
        assert re.findall(r"selected CS Veh: \d+ CS: (\d+)", result.stdout) == [
            "000100", "000100", "000101"]


if __name__ == "__main__":
    exe = Path(sys.argv[1]).resolve()
    run(exe)
    run(exe, gated=False)
    for case in ("early", "defer", "closed", "entry", "reserve"):
        run(exe, ("CS_DEFER_POINTS=100", "EV_ROUTING_RESERVE_SOC=0.05"), opportunity=case)
    for keep in ("true", "false"):
        run(exe, ("CS_SWITCH_MIN_GAIN=2", "CS_SWITCH_MIN_INTERVAL_MS=60000",
                  f"FLAG_KEEP_CHARGING_TARGET={keep}"), switching=True)
    for bad in ("CS_RESELECT_PERIOD_MS=-1", "CS_RESELECT_MIN_INTERVAL_MS=1.5",
                "CS_RESELECT_PERIOD_MS=4294967296", "CS_SWITCH_MIN_GAIN=-1",
                "CS_SWITCH_MIN_GAIN=nan", "CS_SWITCH_MIN_INTERVAL_MS=2.5",
                "CS_DEFER_POINTS=10,,11", "CS_DEFER_MAX_MS=-1"):
        run(exe, (bad,), invalid=True)
