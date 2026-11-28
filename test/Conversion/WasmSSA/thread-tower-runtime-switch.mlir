// Forward the latest context on default/case edges with distinct operand lists.
// RUN: jit-calc-opt --thread-tower-runtime-context %s | FileCheck %s
// RUN: jit-calc-opt --thread-tower-runtime-context --convert-tower-runtime-to-llvm %s | FileCheck %s --check-prefix=LOWER --implicit-check-not=tower_runtime --implicit-check-not=unrealized_conversion_cast

// CHECK-LABEL: func.func @choose(
// CHECK-SAME: %{{arg[0-9]+}}: i32, %{{arg[0-9]+}}: i32, %{{arg[0-9]+}}: i32, %{{arg[0-9]+}}: i64, %[[ENTRY_CTX:arg[0-9]+]]: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
// CHECK: %[[CTX:[0-9]+]] = tower_runtime.increment_count %[[ENTRY_CTX]]
// CHECK-NEXT: cf.switch %{{arg[0-9]+}} : i32, [
// CHECK-NEXT: default: ^[[EXIT:bb[0-9]+]](%{{arg[0-9]+}}, %[[CTX]] : i32, !tower_runtime.ctx),
// CHECK-NEXT: 0: ^[[EXIT]](%{{arg[0-9]+}}, %[[CTX]] : i32, !tower_runtime.ctx),
// CHECK-NEXT: 1: ^[[WIDE:bb[0-9]+]](%{{arg[0-9]+}}, %{{arg[0-9]+}}, %[[CTX]] : i64, i32, !tower_runtime.ctx)
// CHECK-NEXT: ]
// CHECK: ^[[EXIT]](%[[VALUE:[a-z0-9]+]]: i32, %[[INCOMING:[a-z0-9]+]]: !tower_runtime.ctx):
// CHECK-NEXT: return %[[VALUE]], %[[INCOMING]] : i32, !tower_runtime.ctx
// CHECK: ^[[WIDE]](%{{[a-z0-9]+}}: i64, %[[VALUE:[a-z0-9]+]]: i32, %[[INCOMING:[a-z0-9]+]]: !tower_runtime.ctx):
// CHECK-NEXT: return %[[VALUE]], %[[INCOMING]] : i32, !tower_runtime.ctx
// LOWER-LABEL: func.func @choose(
// LOWER: cf.switch
// LOWER: default: ^{{bb[0-9]+}}({{.*}} : i32, !llvm.struct<(ptr, ptr, i64, i64)>),
// LOWER: 0: ^{{bb[0-9]+}}({{.*}} : i32, !llvm.struct<(ptr, ptr, i64, i64)>),
// LOWER: 1: ^{{bb[0-9]+}}({{.*}} : i64, i32, !llvm.struct<(ptr, ptr, i64, i64)>)
func.func @choose(%flag: i32, %x: i32, %y: i32, %z: i64) -> i32 {
  tower_runtime.charge
  cf.switch %flag : i32, [default: ^exit(%x : i32),
                        0: ^exit(%y : i32),
                        1: ^wide(%z, %y : i64, i32)]
^exit(%value: i32):
  return %value : i32
^wide(%unused: i64, %wideValue: i32):
  return %wideValue : i32
}
