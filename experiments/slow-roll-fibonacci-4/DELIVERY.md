# Fibonacci-only delivery stack

The implementation is arranged as eleven stacked, single-commit PRs. Each
piece includes its relevant documentation and small tests, builds with the
base LLVM pin, and passes formatting and the retained project checks on its
own. No permanent CI workflow is added.

Each piece adds its compiler passes to the main transform or conversion
library. The driver and host lifecycle remain in the experiment. Supported
operations are determined by lowering, rather than
a whitelist of the instructions appearing in Fibonacci.

| Piece | Capability | Review focus |
| --- | --- | --- |
| 1 | Promote locals to SSA | Driver-owned preparation and execution; check for leftover memory slots. |
| 2 | Explicit CPS | Declare points and materialize authored transfers as ordinary functions. |
| 3 | Automatic outlining | Compute live payloads and outline the prepared scalar CFG. |
| 4 | Shared budget markers | Reuse SRF3 charges/checkpoints and assign stable charge identities. |
| 5 | Value context | Reuse context threading while retaining markers for SRF4. |
| 6 | Instruction groups | Group each charged instruction and its internal helper CFG. |
| 7 | Native continuations | Assign inline/overflow words and use mandatory-tail-call dispatch. |
| 8 | Save/resume | Retain one invocation and resume its saved point. |
| 9 | Exact fuel | Suspend before unaffordable instructions and finish on the last unit. |
| 10 | Mixed dispatch | Select affordable high chains with canonical fine fallback. |
| 11 | Fibonacci game | Retain launch input across ticks and publish completed results. |

Use the root `build` directory for full builds. Keep a small independent oracle
for Fibonacci results and tick costs. Test transformations locally with compact
IR examples; avoid broad instruction matrices, large generated fixture sets,
and scale tests unrelated to the game.

The earlier memory, guest stack/heap, and cross-target experiments remain in
[historical evidence](../../wiki/sources/srf4-design-evidence.md). Their results
apply to their recorded revisions, not automatically to a rewritten commit.
