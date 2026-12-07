;; Select a value, then pass it to a host import to test metering boundaries.
;; Regenerate: wat2wasm select-and-call.wat -o select-and-call.wasm
(module
  (import "env" "observe" (func $observe (param i32) (result i32)))
  (func (export "tick") (param i32) (result i32)
    i32.const 7
    i32.const 9
    local.get 0
    select
    call $observe))
