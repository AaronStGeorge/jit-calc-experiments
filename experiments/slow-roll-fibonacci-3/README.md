# `slow-roll-fibonacci-3`

SRF3 runs alongside unchanged SRF2. Its front end uses the
[MLIR WebAssembly importer](https://discourse.llvm.org/t/rfc-mlir-dialect-for-webassembly/86758/41)
to import player code as WasmSSA, then uses the shared TowerRuntime to run
metered player code cooperatively.

## Running

Run `build/bin/srf3-driver` with no arguments to JIT the checked-in
[Fibonacci fixture](fixtures/fib.wasm), copied byte-for-byte from SRF2. The
20-tick game uses LLVM ORC and prints the same numeric rows as SRF2, with a
budget of **256 instructions per tick**. `--budget=0` skips both starting and
resuming player code; the user column stays at `-1`. Pass a Wasm file or `-`
for stdin to override the default fixture. The game entry must take and return
one `i32`.

## Inspecting the pipeline

```sh
build/bin/srf3-driver --stop-after=import experiments/slow-roll-fibonacci-3/fixtures/fib.wasm
build/bin/srf3-driver --stop-after=llvm-ir experiments/slow-roll-fibonacci-3/fixtures/fib.wasm -o fib.ll
```

`--stop-after=import` prints WasmSSA, including the nested blocks and loop in
`@fib`. `--stop-after=instrument` adds `tower_runtime.charge` and
`tower_runtime.checkpoint` markers. Straight-line instructions charge before
execution and checkpoint afterward, regardless of opcode or value type.
Unlike SRF2, SRF3 charges every function return, including implicit fallthrough
and branches imported as `wasmssa.return`. A return can spend the last unit
and finish on the same tick: it hands control back to the host without
another checkpoint. Structural `wasmssa.block_return` remains free.

For explicit stops, omitted input or `-` reads stdin. Output goes to stdout
unless `-o` names a file.

Use `--stop-after=shim` to import, meter, raise, and thread the TowerRuntime
context through the control-flow graph. This stage replaces the budget markers
with `increment_count` and `check_swap`, then adds `@fib_shim` using the shared
shim pass. The shim takes three pointers (context, inputs, outputs) and calls
`@fib` with the context first. External declarations and calls to them are
unchanged.

To inspect the intermediate stages separately, pipe `--stop-after=instrument`
output into `build/bin/jit-calc-opt --raise-metered-wasm`. Add
`--thread-tower-runtime-context` to replace the markers and thread the context
without generating the shim. Calls to marked functions are not rewritten and
are rejected at this stage.

`--stop-after=llvm-ir` emits native LLVM IR without running the game. It uses
the same lowering pipeline as the JIT: TowerRuntime to LLVM, SCF to CF, common
LLVM conversion, and cast reconciliation. Both shim and LLVM output accept
`--entry=NAME` (default `fib`) to generate `<NAME>_shim`. The AOT integration
tests turn the emitted IR into objects with `llc` and link them against
TowerRuntime; the game regression separately exercises ORC.

The pinned LLVM fork supports untyped `select`. `select` and a Wasm call to a
host import each cost one budget unit in SRF3. The call checkpoints after the
host returns, before the next guest instruction; the host body itself is not
metered. When linking an exported object, bind host imports by their
`module::name` symbol (for example, `env::observe`). The linked integration test
uses the [select-and-call fixture](../../unittests/integration/fixtures/select-and-call.wat)
to check yielding before or after the callback and completion at the exact budget.

This is a native-code experiment for the supported fixtures, not a Wasm
sandbox. The toy ORC game does not bind Wasm host imports. Typed `select`,
`nop`, and code in an unreachable tail are outside the pinned importer's subset.
