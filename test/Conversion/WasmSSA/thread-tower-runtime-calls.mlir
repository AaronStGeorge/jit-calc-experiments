// Carry callee charges back through calls, including void, multi-result, and recursive calls.
// RUN: jit-calc-opt --thread-tower-runtime-context %s | FileCheck %s
// RUN: jit-calc-opt --thread-tower-runtime-context --convert-tower-runtime-to-llvm %s | FileCheck %s --check-prefix=LOWER --implicit-check-not=tower_runtime --implicit-check-not=unrealized_conversion_cast

// CHECK-LABEL: func.func @caller(
// CHECK-SAME: %[[X:arg[0-9]+]]: i32, %[[Y:arg[0-9]+]]: i64, %[[CTX:arg[0-9]+]]: !tower_runtime.ctx) -> (i32, i64, !tower_runtime.ctx)
// CHECK-NEXT: %[[VOID:[0-9]+]] = call @noop(%[[CTX]]) : (!tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: %[[CALL:[0-9]+]]:3 = call @pair(%[[X]], %[[Y]], %[[VOID]]) : (i32, i64, !tower_runtime.ctx) -> (i32, i64, !tower_runtime.ctx)
// CHECK-NEXT: %[[CHECK:[0-9]+]] = tower_runtime.check_swap %[[CALL]]#2
// CHECK-NEXT: return %[[CALL]]#0, %[[CALL]]#1, %[[CHECK]] : i32, i64, !tower_runtime.ctx
// LOWER-LABEL: func.func @caller(
// LOWER-SAME: !llvm.struct<(ptr, ptr, i64, i64)>
// LOWER: call @pair({{.*}}) : (i32, i64, !llvm.struct<(ptr, ptr, i64, i64)>) -> (i32, i64, !llvm.struct<(ptr, ptr, i64, i64)>)
// LOWER: return {{.*}} : i32, i64, !llvm.struct<(ptr, ptr, i64, i64)>
func.func @caller(%x: i32, %y: i64) -> (i32, i64) {
  func.call @noop() : () -> ()
  %a, %b = func.call @pair(%x, %y) : (i32, i64) -> (i32, i64)
  tower_runtime.checkpoint
  return %a, %b : i32, i64
}

// CHECK-LABEL: func.func @noop(
// CHECK-SAME: %[[CTX:arg[0-9]+]]: !tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: return %[[CTX]] : !tower_runtime.ctx
func.func @noop() {
  return
}

// CHECK-LABEL: func.func @pair(
// CHECK-SAME: %[[X:arg[0-9]+]]: i32, %[[Y:arg[0-9]+]]: i64, %[[CTX:arg[0-9]+]]: !tower_runtime.ctx) -> (i32, i64, !tower_runtime.ctx)
// CHECK: %[[CHARGE:[0-9]+]] = tower_runtime.increment_count %[[CTX]]
// CHECK-NEXT: return %[[X]], %[[Y]], %[[CHARGE]] : i32, i64, !tower_runtime.ctx
func.func @pair(%x: i32, %y: i64) -> (i32, i64) {
  tower_runtime.charge
  return %x, %y : i32, i64
}

// Both recursive directions use the new signatures regardless of definition order.
// CHECK-LABEL: func.func @first(
// CHECK: %[[NEXT:[0-9]+]] = call @second(%{{arg[0-9]+}}) : (!tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: return %[[NEXT]] : !tower_runtime.ctx
func.func @first() {
  func.call @second() : () -> ()
  return
}
// CHECK-LABEL: func.func @second(
// CHECK: %[[NEXT:[0-9]+]] = call @first(%{{arg[0-9]+}}) : (!tower_runtime.ctx) -> !tower_runtime.ctx
// CHECK-NEXT: return %[[NEXT]] : !tower_runtime.ctx
func.func @second() {
  func.call @first() : () -> ()
  return
}

// Initializer and host signatures remain unchanged, including their call sites.
// CHECK-LABEL: func.func private @"env::init"()
// CHECK-LABEL: func.func @"memory::initializer"() attributes {initializer}
// CHECK-NEXT: call @"env::init"() : () -> ()
// CHECK-NEXT: return
// CHECK: call @"memory::initializer"() : () -> ()
func.func private @"env::init"()
func.func @"memory::initializer"() attributes {initializer} {
  func.call @"env::init"() : () -> ()
  return
}
func.call @"memory::initializer"() : () -> ()
