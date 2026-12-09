# Slow roll Fibonacci 4: Select affordable high or low blocks

This experimental slice uses the existing Fibonacci Wasm fixture and the
LLVM pin from `vibesperimentation`. Guest memory/global accesses, general Wasm
conformance, and scale tests are outside its scope.

```sh
cmake --build build --parallel 4
cmake --build build --target check-srf4
build/bin/srf4-driver --arg=5
```

The call returns `5`. `--emit=import|raised|promoted|prepared|llvm-ir` inspects
the implemented stages.

Explicit CPS programs can be checked and lowered with `jit-calc-opt
--srf4-cps-to-functions`. Points declare ordered inputs, bodies are isolated,
and transfers forward those payloads.

`--run=direct|cps` compares the prepared CFG with automatically outlined
ordinary-call functions. Liveness includes values needed by later successors.

The pipeline reuses SRF3 instruction-budget instrumentation and raising.
Charges receive stable function-local IDs; checkpoints add no instruction cost.
Markers survive local promotion and are erased before unmetered LLVM execution.

`--with-context` forwards a value context; `--observe-context` also prints its
instruction-entry count. Shared threading retains the charge before its count
update, leaving checkpoints for SRF4. Default SRF3 behavior is unchanged.

`--granularity=instruction` groups each charge and its internal helper CFG.
Administrative entry runs once. The same outliner closes each group over live
inputs; marker-free helper cycles are rejected.

`--run=hybrid` executes native continuations. Two scalar words are inline;
remaining words use one invocation-owned overflow buffer. Every cycle transfer
is a mandatory tail call. Start has a pointer-only host ABI.

`--step-instructions` saves before each instruction and resumes its live
payload. Code, descriptor, context identity, and overflow outlive every pause.
Resume rejects invalid state or a point belonging to another program.

`--budgets=0,0,29,1 --arg=1` gives successive replacement budgets to one
invocation. Zero fuel preserves the pending instruction; the final unit can
finish immediately. Original input is retained across resumes.

`--dispatch=mixed` with budgets admits bounded high chains when their complete
cost fits. Otherwise the same canonical point executes one instruction.
`--runtime-stats` exposes admitted high entries for a small selection check.

The driver owns entry selection, unreachable-block cleanup, upstream pass
pipelines, LLVM export, and JIT setup. The first piece adds one library pass,
`srf4-verify-promoted-locals`; promotion uses MLIR's existing `mem2reg`. Later pieces
add their actual CPS and continuation transformations alongside existing passes.
