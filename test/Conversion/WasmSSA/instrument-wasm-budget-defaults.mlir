// Check the default metering rules for straight-line ops and control flow.
// RUN: jit-calc-opt --instrument-wasm-budget %s | FileCheck %s

// CHECK-LABEL: wasmssa.func exported @wide_mul()
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %[[OPERAND:.*]] = wasmssa.const 3 : i64
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %[[PRODUCT:.*]] = wasmssa.mul %[[OPERAND]] %[[OPERAND]] : i64
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.return %[[PRODUCT]] : i64
wasmssa.func exported @wide_mul() -> i64 {
  %operand = wasmssa.const 3 : i64
  %product = wasmssa.mul %operand %operand : i64
  wasmssa.return %product : i64
}

// An if has no following instruction in its block, even without an else.
// The taken path checks in its region and the untaken path checks at the join.
// CHECK-LABEL: wasmssa.func exported @conditional(
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %[[COND:.*]] = wasmssa.local_get
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.if %[[COND]] : {
// CHECK-NEXT:      tower_runtime.checkpoint
// CHECK-NEXT:      wasmssa.block_return
// CHECK-NEXT:    } > ^[[JOIN:bb[0-9]+]]
// CHECK-NEXT:  ^[[JOIN]]:
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.return
wasmssa.func exported @conditional(%arg: !wasmssa<local ref to i32>) {
  %cond = wasmssa.local_get %arg : ref to i32
  wasmssa.if %cond : {
    wasmssa.block_return
  } > ^join
^join:
  wasmssa.return
}
