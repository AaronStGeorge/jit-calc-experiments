// The promotion check accepts memory-free IR without restricting operations or types.
// RUN: jit-calc-opt %s --srf4-verify-promoted-locals | FileCheck %s

// CHECK-LABEL: func.func @forward
// CHECK: arith.addi %arg0, %arg1
// CHECK: cf.br
// CHECK: cf.br
// CHECK: return
func.func @forward(%x: i32, %y: i32) -> i32 {
  %sum = arith.addi %x, %y : i32
  cf.br ^forward
^forward:
  cf.br ^exit
^exit:
  return %sum : i32
}

// CHECK-LABEL: func.func @floating_point
// CHECK: arith.addf
func.func @floating_point(%x: f64) -> f64 {
  %sum = arith.addf %x, %x : f64
  return %sum : f64
}
