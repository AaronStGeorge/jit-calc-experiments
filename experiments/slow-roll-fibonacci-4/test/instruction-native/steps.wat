;; Four shared instruction charges: read, constant, add, return.
(module
  (func (export "inc") (param i32) (result i32)
    local.get 0 i32.const 1 i32.add return))
