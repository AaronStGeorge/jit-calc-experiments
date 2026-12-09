# SRF4 Fibonacci scope and evidence

This page records the Fibonacci-only delivery scope. The detailed earlier
memory, stack/heap, large-payload, and platform experiments are preserved in
[the previous evidence record](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md). Those results describe their recorded revisions and do not establish
support or validation for a rewritten commit.

## Accepted scope

On 2026-12-08 the user narrowed SRF4 to the existing Fibonacci game, retaining
pipeline steps justified by experimentation while removing unrelated capability
and scalability tests. The user approved eleven ordered, independently
reviewable commits and reuse of SRF3's `charge` and `checkpoint` operations.

The scope keeps direct CFG execution, typed CPS, liveness/outlining, instruction
grouping, value context, inline/overflow native continuations, save/resume,
exact fuel, mixed high/low dispatch, and the cooperative game. Guest memory,
globals, stack/heap objects, persistent-instance scenarios, a general Wasm
corpus, and scale-test acceptance requirements are removed.

## Inspected source

The shared [Fibonacci binary](../../experiments/slow-roll-fibonacci-3/fixtures/fib.wasm)
contains i32 locals, constants, addition, comparison, structured control flow,
branches, and an implicit function return. Its memory/global declarations are
unused by the selected function. Entry selection discards those declarations
before raising. Local slots still require the existing promotion pass.

The base project revision `920ed2e47d50e974dd75a7c3c9e94aedb150cbbf` pins LLVM
`2a45fceb7345331d0b4182ec64bbe9e7fba42761`. That revision already supports the
Fibonacci input and the SRF3 game. The SRF4 stack retains this pin; it does not
include the broader Wasm-support commit or instruction-import callback.

[Shared instrumentation](../../lib/Dialect/TowerRuntime/Transforms/InstrumentWasmBudget.cpp)
defines which instructions are charged. SRF4 names those charges before
[shared raising](../../lib/Conversion/WasmSSAToTowerRuntime/RaiseMeteredWasm.cpp).
The identities are IR ordinals, not exact binary byte offsets. The opt-in
[context-threading mode](../../lib/Dialect/TowerRuntime/Transforms/ThreadTowerRuntimeContext.cpp)
retains each charge before its count update and leaves checkpoints for SRF4;
default SRF3 lowering is unchanged.

The base importer leaves a diagnostic callback referencing its parser. SRF4
installs its consuming source diagnostic handler after import, before later
verification and lowering. Import errors still reach the default diagnostic
engine while the parser is alive. This local ordering avoids adding an LLVM
patch solely for post-import reporting.

## Focused correctness evidence

Fibonacci's native continuations require overflow storage even though its guest
body uses no linear memory. The implementation therefore retains reusable
scalar storage and read-before-write transfers. The focused native test checks
the actual Fibonacci payload and mandatory tail-call IR; the former large
argument and million-iteration probes are historical only.

The instruction-cost oracle is independently counted from the Fibonacci body:
nonpositive input takes 9 instructions; positive input takes `12 + 18*n`.
Game tests compare SRF3, fine SRF4, and mixed SRF4 for budgets 0, 1, 4, and 256.
Small authored IR and increment examples isolate forwarding, marker survival,
context updates, grouping, suspension, and exact fuel without a broad corpus.

Each published PR records its own formatting, full-build, and retained-test
gate. Local commands and results are kept under
`build/srf4-team/fib-scope/commit-N/`; these are execution records, separate
from the source inspection above. The maintained commands and limitations are
in [the README](../../experiments/slow-roll-fibonacci-4/README.md).

On 2026-12-09 the user requested removal of redundant guest-signature metadata,
unused math support, and the literal Fibonacci instruction whitelist, and
placement of compiler passes in the main libraries. Context threading and
pre-raising charge identities remain. The revised per-commit execution records
are stored separately under `build/srf4-team/pass-cleanup/commit-N/`.

The user then narrowed the first piece to one library verifier, with selection,
unreachable-block cleanup, standard pass pipelines, LLVM export, and JIT setup
owned by the SRF4 driver. The verifier uses the existing pass header; custom
context conversion first appears with the context piece. The revised records
are under `build/srf4-team/driver-scope/commit-N/`.

The promotion check was then narrowed to leftover `memref` operations and SSA
values. It no longer has an allowed-operation list or scalar/context/CFG-shape
restrictions. Its focused tests reject a remaining local slot and accept
memory-free arithmetic, including an operation and type outside the former
list. Records for this revision are under `build/srf4-team/promotion-check/commit-N/`.

## Historical platform results

The original final head `190161f685b37b09ba079fa3afc4fc206f384a10` passed native
full builds and 90 project tests on Linux ARM64 and Linux x86_64, as recorded
in the archived evidence and
[the original run](https://github.com/AaronStGeorge/jit-calc-experiments/actions/runs/48171167916).
Those are not fresh Linux validation claims for this narrower history.
Permanent GitHub Actions infrastructure remains outside this stack.
