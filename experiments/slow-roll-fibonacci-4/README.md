# Slow roll Fibonacci 4: Promote locals and check for remaining memory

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

The driver owns entry selection, unreachable-block cleanup, upstream pass
pipelines, LLVM export, and JIT setup. The first piece adds one library pass,
`srf4-verify-promoted-locals`; promotion uses MLIR's existing `mem2reg`. Later pieces
add their actual CPS and continuation transformations alongside existing passes.
