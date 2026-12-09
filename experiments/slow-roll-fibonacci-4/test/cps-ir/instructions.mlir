// Source markers survive empty actions; instruction helpers stay internal.
// RUN: jit-calc-opt %s --srf4-form-instruction-cfg > %t.formed
// RUN: jit-calc-opt %t.formed --srf4-form-instruction-cfg > %t.again
// RUN: diff %t.formed %t.again
// RUN: jit-calc-opt %t.formed --srf4-outline-cps | FileCheck %s
// RUN: jit-calc-opt %t.formed --srf4-outline-cps --srf4-cps-to-functions | FileCheck %s --check-prefix=FUNCTIONS

// CHECK-LABEL: tower_runtime.program @mixed
// CHECK-SAME: entry(@entry)
// CHECK-SAME: srf4.instruction_granularity
// CHECK: tower_runtime.point @entry
// CHECK-SAME: srf4.administrative
// CHECK: tower_runtime.point @i1
// CHECK-SAME: srf4.coarse_block = 0 : i64
// CHECK-SAME: srf4.first_in_coarse_block
// CHECK: tower_runtime.point @i3
// CHECK-SAME: srf4.coarse_block = 0 : i64
// CHECK-NOT: srf4.first_in_coarse_block
// CHECK: tower_runtime.point @i20
// CHECK-SAME: srf4.coarse_block = 3 : i64
// CHECK: tower_runtime.block @i1_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 1 : i64
// CHECK-NEXT: tower_runtime.yield @i3
// CHECK: tower_runtime.block @i3_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 3 : i64
// CHECK: cf.cond_br
// CHECK: arith.addi
// CHECK: cf.cond_br
// CHECK: tower_runtime.yield @i20
// CHECK: tower_runtime.block @i20_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 20 : i64
// CHECK: tower_runtime.finish
// FUNCTIONS-LABEL: func.func private @mixed__i3_impl
// FUNCTIONS: tower_runtime.charge {{.*}}srf4.instruction_id = 3 : i64
// FUNCTIONS: cf.cond_br
// FUNCTIONS: arith.addi
// FUNCTIONS: call @mixed__i20_impl
func.func @mixed(%x: i32, %flag: i32) -> i32 {
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  %zero = arith.constant 0 : i32
  %condition = arith.cmpi ne, %flag, %zero : i32
  cf.cond_br %condition, ^helper(%x, %x : i32, i32), ^done(%x : i32)
^helper(%first: i32, %second: i32):
  %sum = arith.addi %first, %second : i32
  cf.cond_br %condition, ^done(%sum : i32), ^forward(%second : i32)
^forward(%value: i32):
  cf.br ^done(%value : i32)
^done(%result: i32):
  tower_runtime.charge {srf4.instruction_id = 20 : i64}
  return %result : i32
}

// The free initializer executes only in the administrative entry. The marked
// loop header is a normal source point, including when its own helper returns.
// CHECK-LABEL: tower_runtime.program @loop
// CHECK: tower_runtime.point @entry
// CHECK: tower_runtime.point @i7
// CHECK: tower_runtime.point @i50
// CHECK: tower_runtime.block @entry_impl
// CHECK: arith.constant 0 : i32
// CHECK: tower_runtime.yield @i7
// CHECK: tower_runtime.block @i7_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 7 : i64
// CHECK: cf.cond_br
// CHECK: tower_runtime.yield @i7
// CHECK: tower_runtime.yield @i50
// CHECK: tower_runtime.block @i50_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 50 : i64
// FUNCTIONS-LABEL: func.func private @loop__i7_impl
// FUNCTIONS: cf.cond_br
// FUNCTIONS: call @loop__i7_impl
func.func @loop(%n: i32) -> i32 {
  %initial = arith.constant 0 : i32
  cf.br ^head(%n, %initial : i32, i32)
^head(%remaining: i32, %total: i32):
  tower_runtime.charge {srf4.instruction_id = 7 : i64}
  %zero = arith.constant 0 : i32
  %done = arith.cmpi eq, %remaining, %zero : i32
  cf.cond_br %done, ^finish(%total : i32), ^step
^step:
  %one = arith.constant 1 : i32
  %next = arith.subi %remaining, %one : i32
  %sum = arith.addi %total, %remaining : i32
  cf.br ^head(%next, %sum : i32, i32)
^finish(%result: i32):
  tower_runtime.charge {srf4.instruction_id = 50 : i64}
  return %result : i32
}

// A shared free join is cloned into both preceding instruction bodies. Its
// original arguments keep the incoming edge's distinct positions and values.
// CHECK-LABEL: tower_runtime.program @shared
// CHECK: tower_runtime.point @entry
// CHECK: tower_runtime.point @i1
// CHECK: tower_runtime.point @i2
// CHECK: tower_runtime.point @i3
// CHECK: tower_runtime.point @i4
// CHECK-NOT: tower_runtime.point
// CHECK: tower_runtime.block @i2_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 2 : i64
// CHECK: cf.br
// CHECK: arith.subi
// CHECK: tower_runtime.yield @i4
// CHECK: tower_runtime.block @i3_impl
// CHECK: tower_runtime.charge {{.*}}srf4.instruction_id = 3 : i64
// CHECK: cf.br
// CHECK: arith.subi
// CHECK: tower_runtime.yield @i4
func.func @shared(%x: i32, %y: i32, %flag: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  %zero = arith.constant 0 : i32
  %take = arith.cmpi ne, %flag, %zero : i32
  cf.cond_br %take, ^left, ^right
^left:
  tower_runtime.charge {srf4.instruction_id = 2 : i64}
  cf.br ^join(%x, %y : i32, i32)
^right:
  tower_runtime.charge {srf4.instruction_id = 3 : i64}
  cf.br ^join(%y, %x : i32, i32)
^join(%a: i32, %b: i32):
  %difference = arith.subi %a, %b : i32
  cf.br ^done(%difference : i32)
^done(%result: i32):
  tower_runtime.charge {srf4.instruction_id = 4 : i64}
  return %result : i32
}
