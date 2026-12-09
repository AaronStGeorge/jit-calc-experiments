// Loop destinations are declared before lowering; exit payloads can be smaller.
module {
  tower_runtime.program @sum : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.point @loop : (i32, i32) -> ()
    tower_runtime.point @body : (i32, i32) -> ()
    tower_runtime.point @done : (i32) -> ()
    tower_runtime.block @entry_impl entry(@entry) {
    ^bb0(%n: i32):
      %zero = arith.constant 0 : i32
      tower_runtime.yield @loop(%n, %zero : i32, i32)
    }
    tower_runtime.block @loop_impl entry(@loop) {
    ^bb0(%n: i32, %sum: i32):
      %zero = arith.constant 0 : i32
      %more = arith.cmpi sgt, %n, %zero : i32
      tower_runtime.cond_yield %more, @body(%n, %sum : i32, i32), @done(%sum : i32)
    }
    tower_runtime.block @body_impl entry(@body) {
    ^bb0(%n: i32, %sum: i32):
      %one = arith.constant 1 : i32
      %next = arith.subi %n, %one : i32
      %added = arith.addi %sum, %n : i32
      tower_runtime.yield @loop(%next, %added : i32, i32)
    }
    tower_runtime.block @done_impl entry(@done) {
    ^bb0(%sum: i32):
      tower_runtime.finish %sum : i32
    }
  }
}
