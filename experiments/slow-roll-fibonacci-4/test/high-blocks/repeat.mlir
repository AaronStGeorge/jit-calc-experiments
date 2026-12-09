// Even an interior repeated point terminates a high chain without rejecting fine IR.
// RUN: jit-calc-opt %s --srf4-plan-high-blocks | FileCheck %s
// CHECK: srf4.high_planned
// CHECK: tower_runtime.point @root
// CHECK-SAME: srf4.high_chain = [@root, @a, @b]
// CHECK-NOT: srf4.high_chain
tower_runtime.program @repeat : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.administrative}
  tower_runtime.point @root : (i32, !tower_runtime.ctx) -> () {srf4.coarse_block = 0 : i64, srf4.first_in_coarse_block, srf4.instruction_id = 1 : i64}
  tower_runtime.point @a : (i32, !tower_runtime.ctx) -> () {srf4.coarse_block = 0 : i64, srf4.instruction_id = 2 : i64}
  tower_runtime.point @b : (i32, !tower_runtime.ctx) -> () {srf4.coarse_block = 0 : i64, srf4.instruction_id = 3 : i64}
  tower_runtime.block @bootstrap entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.yield @root(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @root_impl entry(@root) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.yield @a(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @a_impl entry(@a) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 2 : i64}
    tower_runtime.yield @b(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @b_impl entry(@b) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 3 : i64}
    tower_runtime.yield @a(%x, %ctx : i32, !tower_runtime.ctx)
  }
}
