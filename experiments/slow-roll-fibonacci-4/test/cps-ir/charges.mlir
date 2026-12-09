// Coarse outlining preserves charge identity without creating checkpoint points.
// RUN: jit-calc-opt %s --srf4-outline-cps --srf4-cps-to-functions | FileCheck %s
// CHECK-LABEL: func.func private @charges__bb0_impl
// CHECK: tower_runtime.charge {srf4.instruction_id = 0 : i64}
// CHECK: call @charges__bb1_impl
// CHECK-LABEL: func.func private @charges__bb1_impl
// CHECK: tower_runtime.charge {srf4.instruction_id = 1 : i64}
// CHECK: return
func.func @charges(%x: i32) -> i32 {
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 0 : i64}
  cf.br ^exit
^exit:
  tower_runtime.checkpoint
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  return %x : i32
}
