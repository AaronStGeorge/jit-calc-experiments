// A local read disappears during promotion, while its shared charge survives.
wasmssa.func exported @inc(%x: !wasmssa<local ref to i32>) -> i32 {
  %value = wasmssa.local_get %x : ref to i32
  %one = wasmssa.const 1 : i32
  %sum = wasmssa.add %value %one : i32
  wasmssa.return %sum : i32
}
