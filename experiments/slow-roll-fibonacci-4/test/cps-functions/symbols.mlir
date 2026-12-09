// Flattened private symbols may collide with unrelated functions or other programs.
module {
  func.func @guest__entry_impl(%x: i32) -> i32 {
    return %x : i32
  }
  tower_runtime.program @guest : () -> i32 entry(@entry) {
    tower_runtime.point @entry : () -> ()
    tower_runtime.block @entry_impl entry(@entry) {
      %value = arith.constant 42 : i32
      tower_runtime.finish %value : i32
    }
  }
  tower_runtime.program @second : () -> i32 entry(@entry) visibility "private" {
    tower_runtime.point @entry : () -> ()
    tower_runtime.point @done : (i32) -> ()
    tower_runtime.block @entry_impl entry(@entry) {
      %value = arith.constant 17 : i32
      tower_runtime.yield @done(%value : i32)
    }
    tower_runtime.block @done_impl entry(@done) {
    ^bb0(%value: i32):
      tower_runtime.finish %value : i32
    }
  }
  tower_runtime.program @empty_chain : () -> i32 entry(@entry) {
    tower_runtime.point @entry : () -> ()
    tower_runtime.point @done : () -> ()
    tower_runtime.block @entry_impl entry(@entry) {
      tower_runtime.yield @done()
    }
    tower_runtime.block @done_impl entry(@done) {
      %value = arith.constant 7 : i32
      tower_runtime.finish %value : i32
    }
  }
}
