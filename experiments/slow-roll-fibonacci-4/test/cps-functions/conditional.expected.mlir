// Complete expected output, parsed and compared with the materialized input.
module {
  func.func private @guest__entry_impl(%x: i32, %y: i32, %flag: i32) -> i32 {
    %zero = arith.constant 0 : i32
    %condition = arith.cmpi ne, %flag, %zero : i32
    cf.cond_br %condition, ^call_left, ^call_right
  ^call_left:
    %l = func.call @guest__left_impl(%x) : (i32) -> i32
    return %l : i32
  ^call_right:
    %r = func.call @guest__right_impl(%y) : (i32) -> i32
    return %r : i32
  }
  func.func private @guest__left_impl(%x: i32) -> i32 {
    return %x : i32
  }
  func.func private @guest__right_impl(%y: i32) -> i32 {
    return %y : i32
  }
  func.func @guest(%x: i32, %y: i32, %flag: i32) -> i32 {
    %result = func.call @guest__entry_impl(%x, %y, %flag) : (i32, i32, i32) -> i32
    return %result : i32
  }
}
