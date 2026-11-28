;; Two calls share one instruction budget, including callee returns.
;; Regenerate: wat2wasm guest-calls.wat -o guest-calls.wasm
(module
  (func $increment (param i32) (result i32)
    local.get 0
    i32.const 1
    i32.add)
  (func (export "calls") (param i32) (result i32)
    local.get 0
    call $increment
    call $increment))
