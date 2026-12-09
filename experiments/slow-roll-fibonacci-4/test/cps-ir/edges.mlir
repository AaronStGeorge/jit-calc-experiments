// Check edge-specific join mappings, repeated operands, loop closure and dead CFG.
// RUN: jit-calc-opt %s --srf4-outline-cps > %t.first
// RUN: FileCheck %s < %t.first
// RUN: jit-calc-opt %s --srf4-outline-cps > %t.second
// RUN: diff %t.first %t.second
// RUN: jit-calc-opt %t.first > %t.roundtrip
// RUN: diff %t.first %t.roundtrip

// CHECK-LABEL: tower_runtime.program @edges
// CHECK: tower_runtime.point @bb0 : (i32, i32, i32) -> ()
// CHECK: tower_runtime.point @bb1 : (i32, i32) -> ()
// CHECK: tower_runtime.point @bb2 : (i32, i32) -> ()
// CHECK: tower_runtime.point @bb3 : (i32, i32, i32) -> ()
// CHECK: tower_runtime.block @bb0_impl
// CHECK: ^bb0(%[[X:.*]]: i32, %[[Y:.*]]: i32, %[[FLAG:.*]]: i32):
// CHECK: tower_runtime.cond_yield %{{.*}}, @bb1(%[[X]], %[[Y]] : i32, i32), @bb2(%[[X]], %[[Y]] : i32, i32)
// CHECK: tower_runtime.block @bb1_impl
// CHECK: ^bb0(%[[LX:.*]]: i32, %[[LY:.*]]: i32):
// CHECK: tower_runtime.yield @bb3(%[[LY]], %[[LX]], %[[LY]] : i32, i32, i32)
// CHECK: tower_runtime.block @bb2_impl
// CHECK: ^bb0(%[[RX:.*]]: i32, %[[RY:.*]]: i32):
// CHECK: tower_runtime.yield @bb3(%[[RX]], %[[RY]], %[[RX]] : i32, i32, i32)
func.func @edges(%x: i32, %y: i32, %flag: i32) -> i32 {
  %zero = arith.constant 0 : i32
  %choose = arith.cmpi ne, %flag, %zero : i32
  cf.cond_br %choose, ^left, ^right
^left:
  cf.br ^join(%y, %x, %y : i32, i32, i32)
^right:
  cf.br ^join(%x, %y, %x : i32, i32, i32)
^join(%a: i32, %b: i32, %c: i32):
  %ab = arith.subi %a, %b : i32
  %abc = arith.addi %ab, %c : i32
  return %abc : i32
}

// The invariant %salt and %one must cross the empty body and the backedge.
// Header payload is [n, acc, salt, one]; body keeps the same original SSA order.
// CHECK-LABEL: tower_runtime.program @loop
// CHECK: tower_runtime.point @bb0 : (i32, i32) -> ()
// CHECK: tower_runtime.point @bb1 : (i32, i32, i32, i32) -> ()
// CHECK: tower_runtime.point @bb2 : (i32, i32, i32, i32) -> ()
// CHECK: tower_runtime.point @bb3 : (i32, i32, i32, i32) -> ()
// CHECK: tower_runtime.point @bb4 : (i32, i32) -> ()
// CHECK: tower_runtime.block @bb1_impl
// CHECK: ^bb0(%[[N:.*]]: i32, %[[ACC:.*]]: i32, %[[SALT:.*]]: i32, %[[ONE:.*]]: i32):
// CHECK: tower_runtime.cond_yield %{{.*}}, @bb2(%[[SALT]], %[[ONE]], %[[N]], %[[ACC]] : i32, i32, i32, i32), @bb4(%[[SALT]], %[[ACC]] : i32, i32)
// CHECK: tower_runtime.block @bb2_impl
// CHECK: ^bb0(%[[BS:.*]]: i32, %[[BO:.*]]: i32, %[[BN:.*]]: i32, %[[BA:.*]]: i32):
// CHECK: tower_runtime.yield @bb3(%[[BS]], %[[BO]], %[[BN]], %[[BA]] : i32, i32, i32, i32)
// CHECK: tower_runtime.block @bb3_impl
// CHECK: ^bb0(%[[SS:.*]]: i32, %[[SO:.*]]: i32, %[[SN:.*]]: i32, %[[SA:.*]]: i32):
// CHECK: %[[NEXT:.*]] = arith.subi %[[SN]], %[[SO]] : i32
// CHECK: %[[SUM:.*]] = arith.addi %[[SA]], %[[SS]] : i32
// CHECK: tower_runtime.yield @bb1(%[[NEXT]], %[[SUM]], %[[SS]], %[[SO]] : i32, i32, i32, i32)
func.func @loop(%count: i32, %salt: i32) -> i32 {
  %one = arith.constant 1 : i32
  %zero = arith.constant 0 : i32
  cf.br ^header(%count, %zero : i32, i32)
^header(%n: i32, %acc: i32):
  %continue = arith.cmpi sge, %n, %one : i32
  cf.cond_br %continue, ^body, ^exit
^body:
  cf.br ^step
^step:
  %next = arith.subi %n, %one : i32
  %sum = arith.addi %acc, %salt : i32
  cf.br ^header(%next, %sum : i32, i32)
^exit:
  %result = arith.addi %acc, %salt : i32
  return %result : i32
}

// Keep public unused arguments and implement unreachable points explicitly.
// CHECK-LABEL: tower_runtime.program @unused
// CHECK: tower_runtime.point @bb0 : (i32, i32) -> ()
// CHECK: tower_runtime.point @bb1 : () -> ()
// CHECK: tower_runtime.block @bb1_impl
// CHECK: tower_runtime.finish
func.func @unused(%x: i32, %unused: i32) -> i32 {
  return %x : i32
^unreachable:
  %zero = arith.constant 0 : i32
  return %zero : i32
}

// Two edges can select the same destination with different argument mappings.
// The join also captures %x, so the true edge repeats it in two payload roles.
// CHECK-LABEL: tower_runtime.program @same_destination
// CHECK: tower_runtime.point @bb0 : (i32, i32, i32) -> ()
// CHECK: tower_runtime.point @bb1 : (i32, i32) -> ()
// CHECK: tower_runtime.block @bb0_impl
// CHECK: ^bb0(%[[DX:.*]]: i32, %[[DY:.*]]: i32, %[[DF:.*]]: i32):
// CHECK: tower_runtime.cond_yield %{{.*}}, @bb1(%[[DX]], %[[DX]] : i32, i32), @bb1(%[[DY]], %[[DX]] : i32, i32)
func.func @same_destination(%x: i32, %y: i32, %flag: i32) -> i32 {
  %zero = arith.constant 0 : i32
  %condition = arith.cmpi ne, %flag, %zero : i32
  cf.cond_br %condition, ^join(%x : i32), ^join(%y : i32)
^join(%selected: i32):
  %result = arith.subi %selected, %x : i32
  return %result : i32
}

// Empty payloads occur naturally when successors need only local constants.
// CHECK-LABEL: tower_runtime.program @empty_transfers
// CHECK: tower_runtime.point @bb0 : (i32) -> ()
// CHECK: tower_runtime.point @bb1 : () -> ()
// CHECK: tower_runtime.point @bb2 : () -> ()
// CHECK: tower_runtime.point @bb3 : () -> ()
// CHECK: tower_runtime.cond_yield %{{.*}}, @bb1(), @bb2()
// CHECK: tower_runtime.yield @bb3()
func.func @empty_transfers(%flag: i32) -> i32 {
  %zero = arith.constant 0 : i32
  %condition = arith.cmpi ne, %flag, %zero : i32
  cf.cond_br %condition, ^forward, ^right
^forward:
  cf.br ^left
^right:
  %seven = arith.constant 7 : i32
  return %seven : i32
^left:
  %nine = arith.constant 9 : i32
  return %nine : i32
}
