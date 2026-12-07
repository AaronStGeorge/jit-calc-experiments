// Reject entry signatures that do not end in context before unpacking buffers.
// RUN: jit-calc-opt --split-input-file --shim-function="function-to-shim=entry" --verify-diagnostics %s

// expected-error @+1 {{expected !tower_runtime.ctx as the last argument and result}}
func.func @entry() {
  return
}

// -----

// The former context-first convention must not silently shift guest fields.
// expected-error @+1 {{expected !tower_runtime.ctx as the last argument and result}}
func.func @entry(%ctx: !tower_runtime.ctx, %x: i32) -> (!tower_runtime.ctx, i32) {
  return %ctx, %x : !tower_runtime.ctx, i32
}

// -----

// A trailing context argument alone does not satisfy the return convention.
// expected-error @+1 {{expected !tower_runtime.ctx as the last argument and result}}
func.func @entry(%ctx: !tower_runtime.ctx) {
  return
}

// -----

// A trailing context result alone does not satisfy the argument convention.
// expected-error @+1 {{expected !tower_runtime.ctx as the last argument and result}}
func.func @entry(%ctx: !tower_runtime.ctx, %x: i32) -> (i32, !tower_runtime.ctx) {
  return %x, %ctx : i32, !tower_runtime.ctx
}

// -----

// Guest result indices must precede the trailing context result too.
// expected-error @+1 {{expected !tower_runtime.ctx as the last argument and result}}
func.func @entry(%x: i32, %ctx: !tower_runtime.ctx) -> (!tower_runtime.ctx, i32) {
  return %ctx, %x : !tower_runtime.ctx, i32
}
