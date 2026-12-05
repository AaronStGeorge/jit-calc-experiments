// Reject cases that would require more than local CFG and signature changes.
// RUN: jit-calc-opt --thread-tower-runtime-context --split-input-file --verify-diagnostics %s

func.func @callee() {
  tower_runtime.checkpoint
  return
}

func.func @caller() {
  // expected-error @+1 {{references marked function @callee; threading context would change its call ABI}}
  func.call @callee() : () -> ()
  return
}

// -----

func.func @unsupported_branch(%flag: i32) {
  tower_runtime.checkpoint
  // expected-error @+1 {{unsupported terminator in a marked function}}
  cf.switch %flag : i32, [default: ^exit]
^exit:
  return
}

// -----

func.func @nested_marker(%flag: i1) {
  scf.if %flag {
    // expected-error @+1 {{must be directly in a module-level func.func body}}
    tower_runtime.checkpoint
  }
  return
}
