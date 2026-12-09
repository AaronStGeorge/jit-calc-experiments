// Require well-formed preserved coarse identities before deriving high chains.
// RUN: jit-calc-opt %s --srf4-plan-high-blocks -split-input-file -verify-diagnostics
// expected-error@+1 {{high-block planning requires instruction granularity}}
tower_runtime.program @coarse : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@root) {
  tower_runtime.point @root : (i32, !tower_runtime.ctx) -> ()
  tower_runtime.block @impl entry(@root) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @missing_coarse : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.administrative}
  // expected-error@+1 {{high-block planning requires a nonnegative i64 coarse block and an optional unit first-in-coarse flag}}
  tower_runtime.point @root : (i32, !tower_runtime.ctx) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @bootstrap entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.yield @root(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @impl entry(@root) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @duplicate_first : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.administrative}
  tower_runtime.point @root : (i32, !tower_runtime.ctx) -> () {srf4.coarse_block = 0 : i64, srf4.first_in_coarse_block, srf4.instruction_id = 1 : i64}
  tower_runtime.block @bootstrap entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.yield @root(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @impl entry(@root) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
  // expected-error@+1 {{coarse block has more than one first point}}
  tower_runtime.point @other : (i32, !tower_runtime.ctx) -> () {srf4.coarse_block = 0 : i64, srf4.first_in_coarse_block, srf4.instruction_id = 2 : i64}
  tower_runtime.block @other_impl entry(@other) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 2 : i64}
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}
