"""Check a four-instruction budget oracle and paired fine/mixed Fibonacci."""
import json
import subprocess
import sys

driver, inc = sys.argv[1:]
maximum = (1 << 64) - 1

def run(options, budgets):
    command = [driver] + options + ["--budgets=" + ",".join(map(str, budgets)),
                                    "--observe-context", "--runtime-stats"]
    result = subprocess.run(command, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, (command, result.stderr)
    return json.loads(result.stdout)

schedules = ((0, 1, 0, 1, 2), (2, 2), (4,), (3,), (maximum,))
payloads = [[41], [41], [41, 1], [42]]
for budgets in schedules:
    actual = run([inc, "--entry=inc", "--arg=41"], budgets)
    consumed = 0
    for budget, tick in zip(budgets, actual["ticks"]):
        used = min(budget, 4 - consumed)
        consumed += used
        assert tick["budget"] == budget and tick["fuel"] == budget - used, tick
        assert tick["context_count"] == consumed, tick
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
