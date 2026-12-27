"""Check the short CTest inventory against the routing tests in the manual."""

import json
import subprocess
import sys
import unittest
from collections import Counter
from pathlib import Path

from strict_routing import StrictRoutingTest


def check(tests):
    commands = {test["name"]: test["command"] for test in tests}
    for name in ("routing-probability", "vehicle-restriction", "cache-approach"):
        if name not in commands or Path(commands[name][0]).stem != name + "-test":
            raise SystemExit("Missing routing unit test: " + name)

    for name in ("routing-probability", "vehicle-restriction", "route-observation",
                 "base-rank", "goal-approach", "cache-approach"):
        command = commands.get(name + "-scenario", [])
        script = name.replace("-", "_") + ".py"
        if not any(Path(arg).name == script for arg in command):
            raise SystemExit("Missing routing scenario: " + script)

    # Preserve the existing charging-costs and preferred-rank selectors.
    # Every strict routing method must be selected by exactly one group.
    methods = unittest.defaultTestLoader.getTestCaseNames(StrictRoutingTest)
    expected = Counter("StrictRoutingTest." + method for method in methods)
    selected = Counter()
    for name in ("strict-routing", "charging-costs", "preferred-rank"):
        command = commands.get(name, [])
        if not any(Path(arg).name == "strict_routing.py" for arg in command):
            raise SystemExit("Missing strict routing group: " + name)
        selected.update(arg for arg in command if arg.startswith("StrictRoutingTest."))
    if selected != expected:
        raise SystemExit(f"Missing: {expected - selected}, extra: {selected - expected}")
    print(f"Routing suite includes 3 unit tests, 6 scripts and {len(methods)} strict cases.")


if __name__ == "__main__":
    command = [sys.argv[1], "--show-only=json-v1", "-L", "^short$"]
    if len(sys.argv) > 2 and sys.argv[2]:
        command.extend(["-C", sys.argv[2]])
    check(json.loads(subprocess.check_output(command))["tests"])
