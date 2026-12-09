// Continuation consumers keep budget markers and count inside their boundary.
// RUN: jit-calc-opt --thread-tower-runtime-context=preserve-budget-markers %s | FileCheck %s --implicit-check-not=tower_runtime.check_swap

// CHECK-LABEL: func.func @count(
// CHECK-SAME: %[[X:arg[0-9]+]]: i32, %[[CTX:arg[0-9]+]]: !tower_runtime.ctx
// CHECK: tower_runtime.checkpoint
// CHECK-NEXT: tower_runtime.charge {srf4.instruction_id = 0 : i64}
// CHECK-NEXT: %[[NEXT:[a-z0-9]+]] = tower_runtime.increment_count %[[CTX]]
// CHECK-NEXT: tower_runtime.checkpoint
// CHECK-NEXT: return %[[X]], %[[NEXT]] : i32, !tower_runtime.ctx
func.func @count(%x: i32) -> i32 {
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 0 : i64}
  tower_runtime.checkpoint
  return %x : i32
}
