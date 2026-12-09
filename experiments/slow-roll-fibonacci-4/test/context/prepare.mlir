// Shared threading preserves the charge/update order without cached ABI metadata.
// RUN: jit-calc-opt %s --thread-tower-runtime-context=preserve-budget-markers=true --srf4-verify-promoted-locals | FileCheck %s --check-prefix=THREAD --implicit-check-not=tower_runtime.check_swap
// THREAD-LABEL: func.func @read(
// THREAD-SAME: %[[X:.*]]: i32, %[[CTX:.*]]: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
// THREAD: tower_runtime.charge {srf4.instruction_id = 0 : i64}
// THREAD-NEXT: %[[ONE:.*]] = tower_runtime.increment_count %[[CTX]] : !tower_runtime.ctx
// THREAD-NEXT: tower_runtime.checkpoint
// THREAD-NEXT: tower_runtime.charge {srf4.instruction_id = 1 : i64}
// THREAD-NEXT: %[[TWO:.*]] = tower_runtime.increment_count %[[ONE]] : !tower_runtime.ctx
// THREAD-NEXT: return %[[X]], %[[TWO]] : i32, !tower_runtime.ctx
func.func @read(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 0 : i64}
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  return %x : i32
}
