// Complete input for the conditional-transfer example in CPSToFunctions.cpp.
module {
  tower_runtime.program @guest : (i32, i32, i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32, i32, i32) -> ()
    tower_runtime.point @left : (i32) -> ()
    tower_runtime.point @right : (i32) -> ()
    tower_runtime.block @entry_impl entry(@entry) {
    ^bb0(%x: i32, %y: i32, %flag: i32):
      %zero = arith.constant 0 : i32
      %condition = arith.cmpi ne, %flag, %zero : i32
      tower_runtime.cond_yield %condition, @left(%x : i32), @right(%y : i32)
    }
    tower_runtime.block @left_impl entry(@left) {
    ^bb0(%x: i32):
      tower_runtime.finish %x : i32
    }
    tower_runtime.block @right_impl entry(@right) {
    ^bb0(%y: i32):
      tower_runtime.finish %y : i32
    }
  }
}
