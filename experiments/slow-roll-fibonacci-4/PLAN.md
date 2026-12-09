# Fibonacci pipeline

The [delivery stack](DELIVERY.md) separates the pipeline into independently
reviewable pieces. The implementation reuses the existing LLVM pin and SRF3
budget instrumentation instead of adding another importer or marker dialect.
The driver sets up existing pass pipelines and native execution. The first
library addition checks that local memory slots were promoted; subsequent
pieces add the actual CPS and continuation transformations.

```text
Wasm import
  -> select exported scalar entry / discard unused declarations
  -> shared instruction-budget instrumentation
  -> assign charge identities
  -> shared marker-preserving Wasm raising
  -> prune unreachable CFG / promote local slots
  -> optional context threading, preserving markers
  -> optional instruction-group formation
  -> check for leftover memref operations and values
  -> outline closed CPS payloads
  -> typed functions (reference path)
     or continuation layouts -> optional high planning -> native functions
  -> LLVM conversion -> JIT -> start / resume
```

Direct execution branches from the promoted CFG. Inspection can stop
at each public stage. Checkpoints remain uncharged; charges survive promotion
until their identities and costs have been captured by the continuation plan.

Native execution uses the same logical payload for fine and mixed dispatch.
The game's per-tick budget replaces remaining fuel, retains an unfinished
invocation's original input, and starts another invocation only on a later tick.

Guest memory, globals, stack/heap storage, and scalability suites are deferred.
See [the design](DESIGN.md) for lifetime and transfer invariants.
