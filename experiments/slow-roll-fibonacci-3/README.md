# `slow-roll-fibonacci-3`

This experiment uses the [MLIR WebAssembly importer](https://discourse.llvm.org/t/rfc-mlir-dialect-for-webassembly/86758/41) to translate a WebAssembly binary to the `wasmssa` dialect.

## Running

From the repository root, after building the project, import SRF3's checked-in
[Fibonacci fixture](fixtures/fib.wasm), copied byte-for-byte from SRF2:

```sh
build/bin/srf3-driver --stop-after=import experiments/slow-roll-fibonacci-3/fixtures/fib.wasm
```

The pinned LLVM fork imports `@fib` with nested blocks, a loop, and Wasm
branches. `import` is the default. Use `--stop-after=instrument` to print the
same WasmSSA with `tower_runtime.charge` and `tower_runtime.checkpoint` markers.
Straight-line instructions charge before execution and checkpoint afterward,
regardless of opcode or value type. Every function return is charged,
including implicit fallthrough and branches imported as `wasmssa.return`.
The charge is not followed by a checkpoint in the returning function. An entry
return finishes the invocation; a guest callee returns its updated context to
the caller's post-call checkpoint. Structural `wasmssa.block_return` remains free.

The driver reads stdin if the input is omitted or `-`, and writes MLIR to
stdout unless `-o` names an output file.

Use `--stop-after=shim` to import, meter, raise, and thread the TowerRuntime
context through the control-flow graph. This stage replaces the budget markers
with `increment_count` and `check_swap`, then adds `@fib_shim` using the shared
shim pass. The shim takes three pointers (context, inputs, outputs) and calls
`@fib` with the context last. Guest functions also return the updated context
last; the shim stores only their guest results. Guest argument and result
indices stay unchanged when the context is appended. Direct guest calls carry
the context back to the caller, including any budget reset after suspension.
External declarations and generated initializers keep their existing ABI.

To inspect the intermediate stages separately, pipe `--stop-after=instrument`
output into `build/bin/jit-calc-opt --raise-metered-wasm`. Add
`--thread-tower-runtime-context` to replace the markers and thread the context
without generating the shim. This pass expects raised Wasm: it threads every
function definition except generated initializers, including definitions with no
budget markers. It handles direct guest calls and CFG branches, including all
`cf.switch` case and default edges.

SRF3 does not yet lower to LLVM IR or execute the imported code. Use
[slow-roll-fibonacci-2](../slow-roll-fibonacci-2) to run the cooperative Fibonacci
demo.
