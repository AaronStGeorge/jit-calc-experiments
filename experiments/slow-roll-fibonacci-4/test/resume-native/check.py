"""Check saved instruction IDs, live payloads, and Fibonacci overflow reuse."""
import json
import subprocess
import sys

driver, inc = sys.argv[1:]
def run(options):
    command = [driver] + options + ["--step-instructions", "--observe-context", "--runtime-stats"]
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, (command, result.stderr)
    return json.loads(result.stdout)

actual = run([inc, "--entry=inc", "--arg=41"])
assert actual["result"] == 42 and actual["context_count"] == 4, actual
stops = actual["stops"]
assert [row["instruction_id"] for row in stops] == [0, 1, 2, 3], stops
assert [row["context_count"] for row in stops] == [0, 1, 2, 3], stops
assert [row["payload"] for row in stops] == [[41], [41], [41, 1], [42]], stops
assert actual["overflow_allocations"] == 0, actual
fib = run(["--arg=4"])
assert fib["result"] == 3 and fib["context_count"] == 84, fib
assert [row["context_count"] for row in fib["stops"]] == list(range(84))
assert fib["overflow_words"] > 0 and fib["overflow_allocations"] == 1
