// Payloads preserve positional duplicates, i1 predicates, and unused inputs.
module {
  tower_runtime.program @payload : (i32, i32, i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32, i32, i32) -> ()
    tower_runtime.point @next : (i1, i32, i32, i32) -> ()
    tower_runtime.block @entry_impl entry(@entry) {
    ^bb0(%x: i32, %y: i32, %unused: i32):
      %condition = arith.cmpi ne, %x, %y : i32
      tower_runtime.yield @next(%condition, %y, %x, %y : i1, i32, i32, i32)
    }
    tower_runtime.block @next_impl entry(@next) {
    ^bb0(%condition: i1, %y: i32, %x: i32, %also_y: i32):
      %selected = arith.select %condition, %x, %y : i32
      %difference = arith.subi %y, %x : i32
      %sum = arith.addi %difference, %also_y : i32
      %result = arith.addi %sum, %selected : i32
      tower_runtime.finish %result : i32
    }
  }
}
