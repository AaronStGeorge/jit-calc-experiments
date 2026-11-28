// Diagnose a terminator outside the raised-Wasm CFG contract.
// RUN: jit-calc-opt --thread-tower-runtime-context --verify-diagnostics %s

func.func @unsupported() {
  // expected-error @+1 {{expected a CFG branch or func.return}}
  ub.unreachable
}
