// Validate matching context suffixes and prevent scalar/context substitution.
// RUN: jit-calc-opt %s -split-input-file -verify-diagnostics
// expected-error@+1 {{context must be a single trailing input and result}}
tower_runtime.program @missing_result : (i32, !tower_runtime.ctx) -> i32 entry(@p) {}

// -----
// expected-error@+1 {{context must be a single trailing input and result}}
tower_runtime.program @misplaced_input : (!tower_runtime.ctx, i32) -> (i32, !tower_runtime.ctx) entry(@p) {}

// -----
// expected-error@+1 {{context must be a single trailing input and result}}
tower_runtime.program @duplicate_input : (i32, !tower_runtime.ctx, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {}

// -----
// expected-error@+1 {{context must be a single trailing input and result}}
tower_runtime.program @misplaced_result : (i32, !tower_runtime.ctx) -> (!tower_runtime.ctx, i32) entry(@p) {}

// -----
tower_runtime.program @missing_payload : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  // expected-error@+1 {{context payload requires one trailing context value}}
  tower_runtime.point @p : (i32) -> ()
}

// -----
tower_runtime.program @misplaced_payload : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  // expected-error@+1 {{context payload requires one trailing context value}}
  tower_runtime.point @p : (!tower_runtime.ctx, i32) -> ()
}

// -----
tower_runtime.program @duplicate_payload : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  // expected-error@+1 {{context payload requires one trailing context value}}
  tower_runtime.point @p : (i32, !tower_runtime.ctx, !tower_runtime.ctx) -> ()
}

// -----
tower_runtime.program @legacy_payload : (i32) -> i32 entry(@p) {
  // expected-error@+1 {{context-free programs cannot carry context payloads}}
  tower_runtime.point @p : (i32, !tower_runtime.ctx) -> ()
}

// -----
tower_runtime.program @scalar_select : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  tower_runtime.point @p : (i32, !tower_runtime.ctx) -> ()
  tower_runtime.block @body entry(@p) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    %take = arith.constant true
    // expected-error@+1 {{CPS arithmetic requires scalar operands and results}}
    %selected = arith.select %take, %ctx, %ctx : !tower_runtime.ctx
    tower_runtime.finish %x, %selected : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @checkpoint : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  tower_runtime.point @p : (i32, !tower_runtime.ctx) -> ()
  tower_runtime.block @body entry(@p) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    // expected-error@+1 {{CPS bodies require supported regionless, trap-free scalar computations}}
    %next = tower_runtime.check_swap %ctx : !tower_runtime.ctx
    tower_runtime.finish %x, %next : i32, !tower_runtime.ctx
  }
}

// -----
tower_runtime.program @missing_finish : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) entry(@p) {
  tower_runtime.point @p : (i32, !tower_runtime.ctx) -> ()
  tower_runtime.block @body entry(@p) {
  ^bb0(%x: i32, %ctx: !tower_runtime.ctx):
    // expected-error@+1 {{finish types do not match the program results}}
    tower_runtime.finish %x : i32
  }
}
