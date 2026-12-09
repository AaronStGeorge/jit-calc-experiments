// Reject malformed markers and invalid instruction/helper/bootstrap contracts.
// RUN: jit-calc-opt %s -split-input-file -verify-diagnostics
tower_runtime.program @missing_attribute : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    // expected-error@+1 {{must be the sole entry marker matching its instruction point}}
    tower_runtime.charge
    tower_runtime.finish %x : i32
  }
}

// -----
tower_runtime.program @missing_marker : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  // expected-error@+1 {{instruction body requires one entry marker}}
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.finish %x : i32
  }
}

// -----
tower_runtime.program @extra_marker : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    // expected-error@+1 {{must be the sole entry marker matching its instruction point}}
    tower_runtime.charge {srf4.instruction_id = 2 : i64}
    tower_runtime.finish %x : i32
  }
}

// -----
tower_runtime.program @wrong_marker : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    // expected-error@+1 {{must be the sole entry marker matching its instruction point}}
    tower_runtime.charge {srf4.instruction_id = 2 : i64}
    tower_runtime.finish %x : i32
  }
}

// -----
tower_runtime.program @bootstrap_transfer : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    // expected-error@+1 {{cannot transfer to the administrative entry}}
    tower_runtime.yield @entry(%x : i32)
  }
}

// -----
tower_runtime.program @bootstrap_conditional : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    %take = arith.constant true
    // expected-error@+1 {{cannot transfer to the administrative entry}}
    tower_runtime.cond_yield %take, @entry(%x : i32), @i1(%x : i32)
  }
}

// -----
tower_runtime.program @helper_cycle : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  // expected-error@+1 {{instruction implementation contains a marker-free helper cycle}}
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    cf.br ^helper
  ^helper:
    cf.br ^helper
  }
}

// -----
tower_runtime.program @duplicate_id : (i32) -> i32 entry(@entry)
    attributes {srf4.instruction_granularity} {
  tower_runtime.point @entry : (i32) -> () {srf4.administrative}
  tower_runtime.point @i1 : (i32) -> () {srf4.instruction_id = 1 : i64}
  // expected-error@+1 {{duplicate instruction ID}}
  tower_runtime.point @i2 : (i32) -> () {srf4.instruction_id = 1 : i64}
  tower_runtime.block @entry_impl entry(@entry) {
  ^bb0(%x: i32):
    tower_runtime.yield @i1(%x : i32)
  }
  tower_runtime.block @i1_impl entry(@i1) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.finish %x : i32
  }
  tower_runtime.block @i2_impl entry(@i2) {
  ^bb0(%x: i32):
    tower_runtime.charge {srf4.instruction_id = 1 : i64}
    tower_runtime.finish %x : i32
  }
}

// -----
tower_runtime.program @basic : (i32) -> i32 entry(@p) {
  tower_runtime.point @p : (i32) -> ()
  // expected-error@+1 {{basic-block implementation requires one body block}}
  tower_runtime.block @body entry(@p) {
  ^bb0(%x: i32):
    cf.br ^helper
  ^helper:
    tower_runtime.finish %x : i32
  }
}
