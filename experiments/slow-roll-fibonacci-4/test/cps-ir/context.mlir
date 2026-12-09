// Context follows all scalar live-ins, including values used only after forwarders.
// RUN: jit-calc-opt %s --srf4-outline-cps | FileCheck %s
// RUN: jit-calc-opt %s --srf4-form-instruction-cfg --srf4-outline-cps | FileCheck %s --check-prefix=FINE
// RUN: jit-calc-opt %s --srf4-outline-cps --srf4-cps-to-functions | FileCheck %s --check-prefix=FUNCTIONS
// RUN: jit-calc-opt %s --srf4-form-instruction-cfg --srf4-outline-cps --srf4-cps-to-functions | FileCheck %s --check-prefix=FUNCTIONS

// CHECK-LABEL: tower_runtime.program @context_forward
// CHECK-SAME: (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
// CHECK: tower_runtime.point @bb1 : (i32, !tower_runtime.ctx) -> ()
// CHECK: tower_runtime.point @bb2 : (i32, !tower_runtime.ctx) -> ()
// CHECK: tower_runtime.block @bb1_impl
// CHECK: ^bb0(%[[VALUE:.*]]: i32, %[[CTX:.*]]: !tower_runtime.ctx):
// CHECK: tower_runtime.yield @bb2(%[[VALUE]], %[[CTX]] : i32, !tower_runtime.ctx)
// FINE-LABEL: tower_runtime.program @context_forward
// FINE: tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> ()
// FINE: tower_runtime.point @i3 : (i32, !tower_runtime.ctx) -> ()
// FINE: tower_runtime.point @i5 : (i32, !tower_runtime.ctx) -> ()
// FUNCTIONS-LABEL: func.func @context_forward(
// FUNCTIONS-SAME: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
// FUNCTIONS: call @context_forward__
// FUNCTIONS: return {{.*}} : i32, !tower_runtime.ctx
func.func @context_forward(%x: i32, %ctx: !tower_runtime.ctx)
    -> (i32, !tower_runtime.ctx) {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  %updated = tower_runtime.increment_count %ctx : !tower_runtime.ctx
  cf.br ^middle(%updated : !tower_runtime.ctx)
^middle(%incoming: !tower_runtime.ctx):
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  cf.br ^last(%incoming : !tower_runtime.ctx)
^last(%final: !tower_runtime.ctx):
  tower_runtime.charge {srf4.instruction_id = 5 : i64}
  return %x, %final : i32, !tower_runtime.ctx
}

// Moving context after external %seed must not change original edge positions.
// CHECK-LABEL: tower_runtime.program @context_loop
// CHECK: tower_runtime.point @bb1 : (i32, i32, !tower_runtime.ctx) -> ()
// CHECK: tower_runtime.point @bb2 : (i32, !tower_runtime.ctx) -> ()
// CHECK: tower_runtime.block @bb1_impl
// CHECK: ^bb0(%[[N:.*]]: i32, %[[SEED:.*]]: i32, %[[IN:.*]]: !tower_runtime.ctx):
// CHECK: %[[NEXTCTX:.*]] = tower_runtime.increment_count %[[IN]]
// CHECK: %[[NEXTN:.*]] = arith.subi %[[N]]
// CHECK: tower_runtime.cond_yield {{.*}}, @bb2(%[[SEED]], %[[NEXTCTX]] : i32, !tower_runtime.ctx), @bb1(%[[NEXTN]], %[[SEED]], %[[NEXTCTX]] : i32, i32, !tower_runtime.ctx)
// FINE-LABEL: tower_runtime.program @context_loop
// FINE: tower_runtime.point @i3 : (i32, i32, !tower_runtime.ctx) -> ()
// FINE: tower_runtime.point @i9 : (i32, !tower_runtime.ctx) -> ()
// FUNCTIONS-LABEL: func.func @context_loop(
// FUNCTIONS-SAME: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
// FUNCTIONS: call @context_loop__
// FUNCTIONS: return {{.*}} : i32, !tower_runtime.ctx
func.func @context_loop(%n: i32, %seed: i32, %ctx: !tower_runtime.ctx)
    -> (i32, !tower_runtime.ctx) {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  cf.br ^head(%n, %ctx : i32, !tower_runtime.ctx)
^head(%remaining: i32, %incoming: !tower_runtime.ctx):
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  %nextctx = tower_runtime.increment_count %incoming : !tower_runtime.ctx
  %one = arith.constant 1 : i32
  %zero = arith.constant 0 : i32
  %nextn = arith.subi %remaining, %one : i32
  %done = arith.cmpi sle, %remaining, %zero : i32
  cf.cond_br %done, ^exit(%nextctx : !tower_runtime.ctx),
                   ^head(%nextn, %nextctx : i32, !tower_runtime.ctx)
^exit(%final: !tower_runtime.ctx):
  tower_runtime.charge {srf4.instruction_id = 9 : i64}
  return %seed, %final : i32, !tower_runtime.ctx
}
