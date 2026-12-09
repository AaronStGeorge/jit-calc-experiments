// Formation rejects missing identities, duplicate offsets and unbounded free CFGs.
// RUN: jit-calc-opt %s --srf4-form-instruction-cfg -split-input-file -verify-diagnostics

// expected-error@+1 {{instruction CFG requires source instruction markers}}
func.func @missing(%x: i32) -> i32 {
  return %x : i32
}

// -----
func.func @duplicate(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  // expected-error@+1 {{duplicate instruction ID}}
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  return %x : i32
}

// -----
// expected-error@+1 {{instruction CFG contains a marker-free helper cycle}}
func.func @free_cycle(%x: i32) -> i32 {
  tower_runtime.charge {srf4.instruction_id = 1 : i64}
  cf.br ^helper
^helper:
  cf.br ^helper
}

// -----
func.func @negative_id(%x: i32) -> i32 {
  // expected-error@+1 {{srf4.instruction_id requires a nonnegative i64}}
  tower_runtime.charge {srf4.instruction_id = -1 : i64}
  return %x : i32
}
