;; Recursively count down and return the original nonnegative input.
;; Regenerate: wat2wasm guest-recursion.wat -o guest-recursion.wasm
(module
  (func $recurse (export "recurse") (param i32) (result i32)
    local.get 0
    i32.eqz
    if (result i32)
      i32.const 0
    else
      local.get 0
      i32.const 1
      i32.sub
      call $recurse
      i32.const 1
      i32.add
    end))
