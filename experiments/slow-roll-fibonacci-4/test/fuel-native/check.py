"""Check a four-instruction budget oracle and paired fine/mixed Fibonacci."""
import json
import subprocess
import sys

driver, inc = sys.argv[1:3]
mixed = len(sys.argv) == 4
maximum = (1 << 64) - 1

def run(options, budgets, high=False):
    command = [driver] + options + ["--budgets=" + ",".join(map(str, budgets)),
                                    "--observe-context", "--runtime-stats"]
    if high:
        command.append("--dispatch=mixed")
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, (command, result.stderr)
    return json.loads(result.stdout)

def without_high(value):
    value = dict(value)
    value.pop("high_entries")
    value["ticks"] = [{key: item for key, item in row.items() if key != "high_entries"}
                      for row in value["ticks"]]
    return value

schedules = ((3,), (4,), (2, 2)) if mixed else ((0, 1, 0, 1, 2), (2, 2), (4,), (3,), (maximum,))
payloads = [[41], [41], [41, 1], [42]]
for budgets in schedules:
    actual = run([inc, "--entry=inc", "--arg=41"], budgets)
    consumed = 0
    for budget, tick in zip(budgets, actual["ticks"]):
        used = min(budget, 4 - consumed)
        consumed += used
        assert tick["budget"] == budget and tick["fuel"] == budget - used, tick
        assert tick["context_count"] == consumed and tick["high_entries"] == 0, tick
        assert tick["status"] == ("finished" if consumed == 4 else "suspended"), tick
        if consumed < 4:
            assert tick["instruction_id"] == consumed and tick["payload"] == payloads[consumed], tick
            assert "result" not in tick
        else:
            assert tick["result"] == 42 and "payload" not in tick
    assert len(actual["ticks"]) == len(budgets)
    assert actual["context_count"] == min(sum(budgets), 4), actual
    assert ("result" in actual) == (consumed == 4), actual
    if consumed == 4:
        assert actual["result"] == 42, actual
    if mixed:
        high = run([inc, "--entry=inc", "--arg=41"], budgets, high=True)
        assert without_high(high) == without_high(actual), (high, actual)
        assert high["high_entries"] == (1 if budgets == (4,) else 0), high

if mixed:
    budgets = (0, 16, 16, 100)
    fine = run(["--arg=4"], budgets)
    high = run(["--arg=4"], budgets, high=True)
    assert without_high(high) == without_high(fine), (high, fine)
    assert high["result"] == 3 and high["context_count"] == 84 and high["high_entries"] > 0
