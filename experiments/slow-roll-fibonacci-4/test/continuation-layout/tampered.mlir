// Native lowering recomputes physical layouts instead of trusting textual attributes.
// RUN: jit-calc-opt %s --srf4-lower-native-cps -split-input-file -verify-diagnostics
// expected-error@+1 {{continuation overflow capacity does not match computed layout}}
tower_runtime.program @capacity : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.overflow_words = 1 : i32} {
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.point_id = 0 : i32, srf4.layout = [{word = 0 : i32}, {context}]}
  tower_runtime.block @impl entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @point_id : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.overflow_words = 0 : i32} {
  // expected-error@+1 {{continuation point metadata does not match computed layout}}
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.point_id = 7 : i32, srf4.layout = [{word = 0 : i32}, {context}]}
  tower_runtime.block @impl entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @word : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@entry) attributes {srf4.overflow_words = 0 : i32} {
  // expected-error@+1 {{continuation point metadata does not match computed layout}}
  tower_runtime.point @entry : (i32, !tower_runtime.ctx) -> () {srf4.point_id = 0 : i32, srf4.layout = [{word = 1 : i32}, {context}]}
  tower_runtime.block @impl entry(@entry) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    tower_runtime.finish %x, %ctx : i32, !tower_runtime.ctx
  }
}

// -----
// expected-error@+1 {{native continuation layouts require trailing context}}
tower_runtime.program @no_context : (i32) -> i32 entry(@entry) {
  tower_runtime.point @entry : (i32) -> ()
  tower_runtime.block @impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.finish %x : i32
  }
}
