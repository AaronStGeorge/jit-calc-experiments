# Slow roll Fibonacci 4

SRF4 runs the existing Fibonacci Wasm program as native continuations. It
preserves live scalar values across pauses, charges exact instruction fuel,
and chooses affordable high blocks or individual instructions.

The prototype uses the LLVM pin from `vibesperimentation`. It reuses SRF3's
`charge`/`checkpoint` instrumentation and marker-preserving Wasm raising.
Instruction identities are function-local charge ordinals, not byte offsets.

The driver assembles the existing import, promotion, LLVM conversion, and JIT
pipeline. Custom compiler passes live alongside the existing
[TowerRuntime transforms](../../lib/Dialect/TowerRuntime/Transforms) and
[LLVM conversions](../../lib/Conversion/TowerRuntimeToLLVM). This directory
contains the experimental driver, host execution helper, and focused tests.
The first piece adds only the local-promotion check to the library; later
pieces introduce the CPS transforms and context-aware LLVM conversion.

## Build and run

Build from the repository root in the existing `build` directory:

```sh
cmake --build build --parallel 4
cmake --build build --target check-jit-calc-experiments --parallel 4
build/bin/srf4-driver --game
build/bin/srf4-driver --game --budget=4 --dispatch=fine
build/bin/srf4-driver --arg=5 --run=direct
build/bin/srf4-driver --arg=5 --run=cps
build/bin/srf4-driver --arg=5 --run=hybrid
```

The individual calls return `5`. The game prints twenty ticks, retains the
input captured when an invocation starts, and publishes completed results on
the same tick. A new invocation starts on a later tick. A zero budget executes
no guest work. The default game budget is 256 and dispatch is mixed.

`--emit=import|raised|promoted|prepared|cps|functions|llvm-ir` inspects the
pipeline. `--granularity=instruction` forms one continuation per charge;
block granularity is retained as an earlier comparison stage. Direct and
ordinary-call CPS execution provide reference paths for small Fibonacci inputs.

## Context and suspended execution

`--with-context` threads an immutable context value. `--observe-context`
also prints its instruction-entry count. With markers present, the shared
threading pass increments after each retained charge and leaves checkpoints
for SRF4 to consume. Its default SRF3 behavior is unchanged.

```sh
build/bin/srf4-driver --arg=1 --step-instructions --observe-context
build/bin/srf4-driver --arg=1 --budgets=0,0,29,1 --observe-context
build/bin/srf4-driver --arg=5 --budgets=10,1000 --dispatch=mixed --runtime-stats
```

Stepping saves before an instruction. Budgeted execution replaces fuel at
each host tick, resumes the saved payload, and finishes immediately if the
last instruction consumes the last unit. A schedule may end while suspended.
The two modes are separate. Saved payload diagnostics contain only live words.

Two scalar words travel in native arguments; remaining words use one buffer
owned by the invocation. Fibonacci itself needs overflow storage. Every native
block/dispatcher transfer is a mandatory tail call. The host calls only the
pointer-based Start/Resume wrappers and keeps the code, descriptor, context
identity, and overflow alive while the invocation is suspended.

Mixed mode fuses bounded chains of existing instruction bodies. It admits a
high block only when its complete charge count fits the remaining fuel;
otherwise the same canonical point executes one instruction. Optional runtime
statistics show overflow allocation and admitted high entries. `--timings`
with the game reports compilation and tick-loop time separately on stderr.

## Scope and tests

This is a scalar Fibonacci prototype. Guest linear-memory accesses, globals,
stack/heap objects, guest calls, broad Wasm conformance, SIMD, scheduling
queues, and scalability stress are outside its scope. Unused memory/global
declarations in the existing Fibonacci module are discarded before raising.
Wasm locals still use temporary memrefs during raising and are promoted to SSA.
Entry selection checks the callable signature without a Fibonacci opcode
whitelist. The promotion check only reports remaining `memref` operations or
values; it does not restrict other operations or types.

Tests focus on the Fibonacci result and game policy, plus small IR examples
for payload forwarding, marker survival, context values, grouping, native
transfers, suspension, fuel, and high/low selection. The former general Wasm
corpus and memory/stack/heap tests are not acceptance requirements.

See [the design](DESIGN.md), [pipeline](PLAN.md), [CPS transformation](CPS-OUTLINING.md),
[delivery pieces](DELIVERY.md), and [historical evidence](../../wiki/sources/srf4-design-evidence.md).
