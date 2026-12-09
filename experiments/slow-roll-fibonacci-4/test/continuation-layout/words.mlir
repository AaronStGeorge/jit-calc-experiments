// Lay out i32/i1 payloads in order; only the first two words are inline.
// RUN: jit-calc-opt %s --srf4-plan-continuation-layouts > %t.once
// RUN: FileCheck %s < %t.once
// RUN: jit-calc-opt %t.once --srf4-plan-continuation-layouts > %t.twice
// RUN: diff %t.once %t.twice

// CHECK-LABEL: tower_runtime.program @words
// CHECK-SAME: srf4.overflow_words = 2 : i32
// CHECK: tower_runtime.point @packed
// CHECK-SAME: srf4.layout = [{word = 0 : i32}, {word = 1 : i32}, {word = 2 : i32}, {word = 3 : i32}, {context}]
// CHECK-SAME: srf4.point_id = 0 : i32
// CHECK: tower_runtime.point @start
// CHECK-SAME: srf4.layout = [{word = 0 : i32}, {word = 1 : i32}, {context}]
// CHECK-SAME: srf4.point_id = 1 : i32
tower_runtime.program @words : (i32, i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@start) {
  // Declaration order, not entry position or symbol sorting, determines IDs.
  tower_runtime.point @packed : (i32, i32, i32, i1, !tower_runtime.ctx) -> ()
  tower_runtime.point @start : (i32, i32, !tower_runtime.ctx) -> ()
  tower_runtime.block @start_impl entry(@start) {
  ^bb0(%x: i32, %y: i32, %ctx: !tower_runtime.ctx):
    %sum = arith.addi %x, %y : i32
    %condition = arith.cmpi ne, %x, %y : i32
    tower_runtime.yield @packed(%y, %sum, %x, %condition, %ctx : i32, i32, i32, i1, !tower_runtime.ctx)
  }
  tower_runtime.block @packed_impl entry(@packed) {
  ^bb0(%y: i32, %sum: i32, %x: i32, %condition: i1, %ctx: !tower_runtime.ctx):
    tower_runtime.finish %sum, %ctx : i32, !tower_runtime.ctx
  }
}

// Even unused bootstrap inputs contribute to the invocation's capacity.
// CHECK-LABEL: tower_runtime.program @bootstrap_max
// CHECK-SAME: srf4.overflow_words = 3 : i32
// CHECK: tower_runtime.point @entry
// CHECK-SAME: srf4.layout = [{word = 0 : i32}, {word = 1 : i32}, {word = 2 : i32}, {word = 3 : i32}, {word = 4 : i32}, {context}]
// CHECK: tower_runtime.point @return
// CHECK-SAME: srf4.layout = [{word = 0 : i32}, {context}]
tower_runtime.program @bootstrap_max : (i32, i32, i32, i32, i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32, i32, i32, i32, i32, !tower_runtime.ctx) -> () {srf4.administrative}
  tower_runtime.point @return : (i32, !tower_runtime.ctx) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32, %a: i32, %b: i32, %c: i32, %d: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.yield @return(%x, %ctx : i32, !tower_runtime.ctx)
  }
  tower_runtime.block @return_impl entry(@return) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// No scalar inputs require neither inline values nor overflow storage.
// CHECK-LABEL: tower_runtime.program @empty
// CHECK-SAME: srf4.overflow_words = 0 : i32
// CHECK: tower_runtime.point @entry
// CHECK-SAME: srf4.layout = [{context}]
tower_runtime.program @empty : (!tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) {
  tower_runtime.point @entry : (!tower_runtime.ctx) -> ()
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%ctx: !tower_runtime.ctx):
    %zero = arith.constant 0 : i32
    tower_runtime.finish %zero, %ctx : i32, !tower_runtime.ctx
  }
}
