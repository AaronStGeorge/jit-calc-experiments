// Thread the latest budget context alongside existing live CFG operands.
// RUN: jit-calc-opt --thread-tower-runtime-context %s | FileCheck %s --implicit-check-not=tower_runtime.charge --implicit-check-not=tower_runtime.checkpoint

// CHECK:       func.func private @"env::observe"(i32)
// CHECK-LABEL: func.func @count(
// CHECK-SAME:    %[[START:[a-z0-9]+]]: i32, %[[KEEP_GOING:[a-z0-9]+]]: i1, %[[CTX:[a-z0-9]+]]: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) {
// CHECK-NEXT:    %[[ENTRY_CHECK:[a-z0-9]+]] = tower_runtime.check_swap %[[CTX]] : !tower_runtime.ctx
// CHECK-NEXT:    cf.br ^[[HEAD:bb[0-9]+]](%[[START]], %[[ENTRY_CHECK]] : i32, !tower_runtime.ctx)
// CHECK-NEXT:  ^[[HEAD]](%[[VALUE:[a-z0-9]+]]: i32, %[[LOOP_CTX:[a-z0-9]+]]: !tower_runtime.ctx):
// CHECK-NEXT:    %[[CHARGED:[a-z0-9]+]] = tower_runtime.increment_count %[[LOOP_CTX]] : !tower_runtime.ctx
// CHECK-NEXT:    %[[CHECKED:[a-z0-9]+]] = tower_runtime.check_swap %[[CHARGED]] : !tower_runtime.ctx
// CHECK-NEXT:    call @"env::observe"(%[[VALUE]]) : (i32) -> ()
// CHECK-NEXT:    cf.cond_br %[[KEEP_GOING]], ^[[HEAD]](%[[VALUE]], %[[CHECKED]] : i32, !tower_runtime.ctx), ^[[FORWARD:bb[0-9]+]](%[[VALUE]], %[[KEEP_GOING]], %[[CHECKED]] : i32, i1, !tower_runtime.ctx)
// CHECK-NEXT:  ^[[FORWARD]](%[[LIVE:[a-z0-9]+]]: i32, %{{[a-z0-9]+}}: i1, %[[PASSED:[a-z0-9]+]]: !tower_runtime.ctx):
// CHECK-NEXT:    cf.br ^[[EXIT:bb[0-9]+]](%[[LIVE]], %[[PASSED]] : i32, !tower_runtime.ctx)
// CHECK-NEXT:  ^[[EXIT]](%[[RESULT:[a-z0-9]+]]: i32, %[[EXIT_CTX:[a-z0-9]+]]: !tower_runtime.ctx):
// CHECK-NEXT:    %[[RETURN_CTX:[a-z0-9]+]] = tower_runtime.check_swap %[[EXIT_CTX]] : !tower_runtime.ctx
// CHECK-NEXT:    return %[[RESULT]], %[[RETURN_CTX]] : i32, !tower_runtime.ctx
// CHECK-LABEL: func.func @unmarked(
// CHECK-SAME: %[[X:arg[0-9]+]]: i32, %[[UNMARKED_CTX:arg[0-9]+]]: !tower_runtime.ctx) -> (i32, !tower_runtime.ctx) {
// CHECK-NEXT:    return %[[X]], %[[UNMARKED_CTX]] : i32, !tower_runtime.ctx
func.func private @"env::observe"(i32)

func.func @count(%start: i32, %keepGoing: i1) -> i32 {
  tower_runtime.checkpoint
  cf.br ^loop(%start : i32)
^loop(%value: i32):
  tower_runtime.charge
  tower_runtime.checkpoint
  func.call @"env::observe"(%value) : (i32) -> ()
  cf.cond_br %keepGoing, ^loop(%value : i32), ^forward(%value, %keepGoing : i32, i1)
^forward(%live: i32, %flag: i1):
  cf.br ^exit(%live : i32)
^exit(%result: i32):
  tower_runtime.checkpoint
  return %result : i32
}

func.func @unmarked(%x: i32) -> i32 {
  return %x : i32
}
