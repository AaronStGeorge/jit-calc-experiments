# Pass-comment style: source evidence

This record supports the [pass-comment guide](../pass-comments.md). It records
writing preferences, not validation of a new compiler change.

## User instructions

During PR #7 review, the user requested that comments in
`lib/Conversion/WasmSSAToTowerRuntime/RaiseMeteredWasm.cpp` focus on explaining
what the code does rather than mentioning upstream, include before/after MLIR,
and be checked by running the actual code. The SRF4 thread supplied the original
request and its implementation history in the 2026-12-06 handoff.

In the SRF3 session on 2026-12-06, the user asked to consult SRF4 about their
preferred comments in passes and use that style. They then narrowed the wiki
update to the preferred comment style.

The repository's `AGENTS.md` separately requires a brief purpose comment in most
source files, including important constraints when useful.

## SRF4 report and retained examples

SRF4 reported that the PR #7 comments were written and independently reviewed,
and that all three before/after examples were executed and compared as canonical
MLIR. The examples explain preserving metering across comparison expansion,
materializing a function parameter's local storage before its existing markers,
and qualifying imported function symbols and calls.

The reviewed source is
[`84d2cadd48f4b3cd171b31a3ddf7bba61ca7c9fd`](https://github.com/AaronStGeorge/jit-calc-experiments/blob/84d2cadd48f4b3cd171b31a3ddf7bba61ca7c9fd/lib/Conversion/WasmSSAToTowerRuntime/RaiseMeteredWasm.cpp).
Local evidence from that review is retained under
`build/pr7-comment-review-20261205/`, including `snippet-results.json`, the
before/actual/expected MLIR files, and `boundary-results.json`. These are the
prior review's results, not a new execution of those examples for this wiki entry.

Conversation sources: SRF3 thread `01a24baf-3bde-7331-9f0c-5d7efad67434` and SRF4
thread `01a24708-c558-7cb0-af09-0175ec5ba89d`.
