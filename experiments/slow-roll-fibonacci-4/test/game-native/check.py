"""Check game input retention, completion ticks, defaults, and CLI boundaries."""

import json
import math
import subprocess
import sys


driver, reference, wasm = sys.argv[1:]


def run(label, command, expected_code=0):
    result = subprocess.run(command, capture_output=True, text=True, timeout=60)
    assert result.returncode == expected_code, (
        label, command, result.returncode, result.stdout, result.stderr)
    return result


def fib(n):
    a, b = 0, 1
    for _ in range(n):
        a, b = b, a + b
    return a


def expected_rows(budget):
    # Manually counted from the shared fib.wasm source instructions: n=0
    # executes 4 prefix + 3 early-exit + final get/implicit return. Positive n
    # executes 4 prefix + 6 setup + 18 per loop + final get/implicit return.
    # Structural blocks/loops/end delimiters are free. No compiler traces or
    # expected output tables determine this oracle.
    pending = None
    completed = -1
    rows = []
    for tick in range(20):
        if budget:
            if pending is None:
                pending = (tick, 9 if tick == 0 else 12 + 18 * tick)
            original_input, remaining = pending
            remaining = max(0, remaining - budget)
            if remaining:
                pending = (original_input, remaining)
            else:
                completed = fib(original_input)
                pending = None  # A new input starts only on a later tick.
        rows.append((fib(tick), completed))
    return rows


def rows(output, version):
    lines = output.splitlines()
    assert lines[:2] == [f"Fibonacci game {version}!", "game  user"], lines[:2]
    parsed = [tuple(map(int, line.split())) for line in lines[2:]]
    assert len(parsed) == 20 and all(len(row) == 2 for row in parsed), parsed
    return parsed


budgets = (0, 1, 4, 256)
for budget in budgets:
    expected = expected_rows(budget)
    baseline = run(f"srf3-{budget}",
                   [reference, wasm, "--entry=fib", f"--budget={budget}"])
    assert rows(baseline.stdout, 3) == expected, (budget, baseline.stdout, expected)
    for dispatch in ("fine", "mixed"):
        actual = run(f"srf4-{dispatch}-{budget}",
                     [driver, wasm, "--entry=fib", "--game", f"--budget={budget}",
                      "--dispatch=" + dispatch])
        assert rows(actual.stdout, 4) == expected, (budget, dispatch,
                                                    actual.stdout, expected)

# Omitted fixture, budget, and dispatch use the established game defaults.
default = run("default-timings", [driver, "--game", "--timings"])
assert rows(default.stdout, 4) == expected_rows(256), default.stdout
timings = json.loads(default.stderr)
assert set(timings) == {"compile_ms", "run_ms"}, timings
assert all(isinstance(value, (int, float)) and math.isfinite(value) and value >= 0
           for value in timings.values()), timings
inspection = run("default-plan", [driver, "--game", "--emit=cps"])
assert "srf4.high_planned" in inspection.stdout


def reject(label, options, diagnostic):
    failed = run(label, [driver, wasm] + options, expected_code=1)
    assert diagnostic in failed.stderr, (label, failed.stderr)


reject("budget-without-game", ["--budget=0"], "--budget requires --game")
reject("timings-without-game", ["--timings"], "--timings requires --game execution")
reject("timings-with-inspection", ["--game", "--emit=cps", "--timings"],
       "--timings requires --game execution")
for index, invalid in enumerate(("", "-1", "18446744073709551616")):
    reject(f"invalid-budget-{index}", ["--game", "--budget=" + invalid],
           "invalid u64 game budget")
for index, conflict in enumerate(("--arg=0", "--budgets=0", "--observe-context")):
    reject(f"conflict-{index}", ["--game", conflict],
           "--game conflicts with per-call inputs and diagnostics")
reject("backend", ["--game", "--run=direct"],
       "--game conflicts with the selected backend")
reject("granularity", ["--game", "--granularity=block"],
       "--game conflicts with the selected granularity")
reject("missing-entry", ["--game", "--budget=0", "--entry=missing"],
       "SRF4 needs a defined exported entry")

print(f"game native: {len(budgets)} budgets, 20 ticks each, SRF3/fine/mixed agree")
