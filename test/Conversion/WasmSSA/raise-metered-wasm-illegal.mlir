// Only the two budget markers are legal TowerRuntime operations during raising.
// RUN: jit-calc-opt --raise-metered-wasm --verify-diagnostics %s

func.func @invalid(%ctx: !tower_runtime.ctx) {
  // expected-error @+1 {{failed to legalize operation 'tower_runtime.check_swap'}}
  %updated = tower_runtime.check_swap %ctx : !tower_runtime.ctx
  return
}
