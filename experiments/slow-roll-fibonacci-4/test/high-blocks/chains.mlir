// Preserve fine points while planning bounded pure prefixes and terminal helpers.
// RUN: jit-calc-opt %s --srf4-verify-promoted-locals --thread-tower-runtime-context=preserve-budget-markers=true --srf4-form-instruction-cfg --srf4-outline-cps --srf4-plan-continuation-layouts --srf4-plan-high-blocks > %t.once
// RUN: FileCheck %s < %t.once
// RUN: jit-calc-opt %t.once --srf4-plan-high-blocks > %t.twice
// RUN: diff %t.once %t.twice

// CHECK-LABEL: tower_runtime.program @linear
// CHECK-SAME: srf4.high_planned
// CHECK: tower_runtime.point @i1
// CHECK-SAME: srf4.high_chain = [@i1, @i3, @i5, @i6]
// CHECK-NOT: srf4.high_chain
func.func @linear(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  %one = arith.constant 1 : i32
  tower_runtime.charge {srf4.instruction_id = 5 : i64}
  %sum = arith.addi %x, %one : i32
  tower_runtime.charge {srf4.instruction_id = 6 : i64}
  return %sum : i32
}

// A normal backedge ends a high block; each invocation still executes two points.
// CHECK-LABEL: tower_runtime.program @backedge
// CHECK: tower_runtime.point @i3
// CHECK-SAME: srf4.high_chain = [@i3, @i5]
// CHECK-NOT: srf4.high_chain
func.func @backedge(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  cf.br ^loop(%x : i32)
^loop(%value: i32):
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  %one = arith.constant 1 : i32
  %next = arith.addi %value, %one : i32
  tower_runtime.charge {srf4.instruction_id = 5 : i64}
  cf.br ^loop(%next : i32)
}

// The branch instruction's helper CFG is included once as the terminal member.
// CHECK-LABEL: tower_runtime.program @terminal_helper
// CHECK: tower_runtime.point @i1
// CHECK-SAME: srf4.high_chain = [@i1, @i3]
// CHECK-NOT: srf4.high_chain
func.func @terminal_helper(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  %zero = arith.constant 0 : i32
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  %condition = arith.cmpi ne, %x, %zero : i32
  cf.cond_br %condition, ^taken, ^next
^taken:
  return %x : i32
^next:
  tower_runtime.charge {srf4.instruction_id = 5 : i64}
  return %zero : i32
}
