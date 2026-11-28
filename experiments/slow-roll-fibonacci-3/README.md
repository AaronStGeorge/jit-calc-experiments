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
The charge is not followed by a checkpoint: returning hands control back to
the host. Structural `wasmssa.block_return` remains free.

The driver reads stdin if the input is omitted or `-`, and writes MLIR to
stdout unless `-o` names an output file.

To raise the instrumented WasmSSA to standard MLIR without lowering the budget
markers, pipe `srf3-driver --stop-after=instrument` output into
`build/bin/jit-calc-opt --raise-metered-wasm`.

SRF3 does not yet lower the markers or execute the imported code. Use
[slow-roll-fibonacci-2](../slow-roll-fibonacci-2) to run the cooperative Fibonacci
demo.
