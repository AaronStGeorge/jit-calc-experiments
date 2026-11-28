// Keep guest buffer field indices unchanged when context is the trailing value.
// RUN: jit-calc-opt --split-input-file --thread-tower-runtime-context --shim-function="function-to-shim=entry" %s | FileCheck %s

// Different input/result types expose off-by-one errors in both buffer layouts.
// CHECK-LABEL: func.func @entry_shim(
// CHECK-SAME: %[[RAW:arg[0-9]+]]: !llvm.ptr, %[[IN:arg[0-9]+]]: !llvm.ptr, %[[OUT:arg[0-9]+]]: !llvm.ptr)
// CHECK-NEXT: %[[CTX:[0-9]+]] = tower_runtime.load %[[RAW]] : !llvm.ptr
// CHECK-NEXT: %[[IN0:[0-9]+]] = llvm.getelementptr %[[IN]][0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.struct<(i32, i64)>
// CHECK-NEXT: %[[X:[0-9]+]] = llvm.load %[[IN0]] : !llvm.ptr -> i32
// CHECK-NEXT: %[[IN1:[0-9]+]] = llvm.getelementptr %[[IN]][0, 1] : (!llvm.ptr) -> !llvm.ptr, !llvm.struct<(i32, i64)>
// CHECK-NEXT: %[[Y:[0-9]+]] = llvm.load %[[IN1]] : !llvm.ptr -> i64
// CHECK-NEXT: %[[CALL:[0-9]+]]:3 = call @entry(%[[X]], %[[Y]], %[[CTX]]) : (i32, i64, !tower_runtime.ctx) -> (i64, i32, !tower_runtime.ctx)
// CHECK-NEXT: %[[OUT0:[0-9]+]] = llvm.getelementptr %[[OUT]][0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.struct<(i64, i32)>
// CHECK-NEXT: llvm.store %[[CALL]]#0, %[[OUT0]] : i64, !llvm.ptr
// CHECK-NEXT: %[[OUT1:[0-9]+]] = llvm.getelementptr %[[OUT]][0, 1] : (!llvm.ptr) -> !llvm.ptr, !llvm.struct<(i64, i32)>
// CHECK-NEXT: llvm.store %[[CALL]]#1, %[[OUT1]] : i32, !llvm.ptr
// CHECK-NEXT: return
func.func @entry(%x: i32, %y: i64) -> (i64, i32) {
  return %y, %x : i64, i32
}

// -----

// A function with no guest results must not write its context to the output.
// CHECK-LABEL: func.func @entry_shim(
// CHECK-SAME: %[[RAW:arg[0-9]+]]: !llvm.ptr, %[[IN:arg[0-9]+]]: !llvm.ptr, %{{arg[0-9]+}}: !llvm.ptr)
// CHECK-NEXT: %[[CTX:[0-9]+]] = tower_runtime.load %[[RAW]] : !llvm.ptr
// CHECK-NEXT: %[[IN0:[0-9]+]] = llvm.getelementptr %[[IN]][0, 0] : (!llvm.ptr) -> !llvm.ptr, !llvm.struct<(i32)>
// CHECK-NEXT: %[[X:[0-9]+]] = llvm.load %[[IN0]] : !llvm.ptr -> i32
// CHECK-NEXT: %{{[0-9]+}} = call @entry(%[[X]], %[[CTX]]) : (i32, !tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: return
func.func @entry(%x: i32) {
  return
}

// -----

// Empty guest input/output lists require only loading and forwarding context.
// CHECK-LABEL: func.func @entry_shim(
// CHECK-SAME: %[[RAW:arg[0-9]+]]: !llvm.ptr, %{{arg[0-9]+}}: !llvm.ptr, %{{arg[0-9]+}}: !llvm.ptr)
// CHECK-NEXT: %[[CTX:[0-9]+]] = tower_runtime.load %[[RAW]] : !llvm.ptr
// CHECK-NEXT: %{{[0-9]+}} = call @entry(%[[CTX]]) : (!tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: return
func.func @entry() {
  return
}
