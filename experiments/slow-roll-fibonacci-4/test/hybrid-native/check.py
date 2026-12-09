"""Exercise the hybrid ABI with Fibonacci's live scalar payloads."""
import json
import subprocess
import sys

driver = sys.argv[1]
for granularity in ("block", "instruction"):
    command = [driver, "--run=hybrid", "--arg=10", "--granularity=" + granularity,
               "--runtime-stats"]
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, (command, result.stderr)
    actual = json.loads(result.stdout)
    assert actual["result"] == 55, actual
    assert actual["overflow_words"] > 0 and actual["overflow_allocations"] == 1, actual
