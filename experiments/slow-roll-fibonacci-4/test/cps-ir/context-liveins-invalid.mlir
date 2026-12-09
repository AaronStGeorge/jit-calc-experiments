// Multiple independently live context versions cannot be one continuation payload.
// RUN: jit-calc-opt %s --srf4-outline-cps -verify-diagnostics
// expected-error@+1 {{each outlined payload must carry exactly the program's current context}}
func.func @two_versions(%x: i32, %ctx: !tower_runtime.ctx)
    -> (i32, !tower_runtime.ctx) {
  %updated = tower_runtime.increment_count %ctx : !tower_runtime.ctx
  cf.br ^next(%updated : !tower_runtime.ctx)
^next(%current: !tower_runtime.ctx):
  %ignored = tower_runtime.increment_count %ctx : !tower_runtime.ctx
  return %x, %current : i32, !tower_runtime.ctx
}
