"""Check explicit value contexts against Fibonacci's source instruction counts."""
import json
import subprocess
import sys

driver = sys.argv[1]
def run(options):
    command = [driver] + options
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, (command, result.stderr)
    return json.loads(result.stdout)

assert run(["--arg=4", "--run=direct", "--with-context"]) == 3
# n=0: 4 prefix + 3 early exit + final read/return. n>0: 12 + 18*n.
for backend in ("direct", "cps"):
    for argument, value, count in ((0, 0, 9), (4, 3, 84)):
        actual = run(["--run=" + backend, "--arg=" + str(argument), "--observe-context"])
        assert actual == {"result": value, "context_count": count}, actual
