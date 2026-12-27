"""Check the error path in a separate process, including the failure reason."""

import subprocess
import sys

result = subprocess.run(
    [sys.argv[1], "missing-intersection"], capture_output=True, text=True, timeout=10
)
expected = "ERROR: RoutingLink[PR103-ID] has no _inter.\n"
if result.returncode != 1 or result.stderr != expected:
    sys.exit(f"Expected exit 1 and {expected!r}, got {result.returncode} and {result.stderr!r}")
