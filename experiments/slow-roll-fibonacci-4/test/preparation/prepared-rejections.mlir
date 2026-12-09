// Prepared verification rejects local storage left behind by promotion.
// RUN: jit-calc-opt %s --srf4-verify-promoted-locals --verify-diagnostics

func.func @storage(%x: i32) -> i32 {
  // expected-error@+1 {{unpromoted memref operation or value remains}}
  %slot = memref.alloca() : memref<i32>
  memref.store %x, %slot[] : memref<i32>
  return %x : i32
}
