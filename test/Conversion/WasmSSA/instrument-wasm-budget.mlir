// Check per-instruction metering and checkpoints on every control-flow entry.
// RUN: jit-calc-opt --instrument-wasm-budget %s | FileCheck %s

wasmssa.import_func "observe" from "env" as @observe : (i32) -> ()

// CHECK-LABEL: wasmssa.func exported @scalar(
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    %{{.*}} = wasmssa.local of type i32
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.local_get
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.const 1 : i32
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.add
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.local_set
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.local_tee
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.ge_si
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.lt_si
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    %{{.*}} = wasmssa.select
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.call @observe
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.return
wasmssa.func exported @scalar(%arg: !wasmssa<local ref to i32>) -> i32 {
  %local = wasmssa.local of type i32
  %input = wasmssa.local_get %arg : ref to i32
  %one = wasmssa.const 1 : i32
  %sum = wasmssa.add %input %one : i32
  wasmssa.local_set %local : ref to i32 to %sum : i32
  %saved = wasmssa.local_tee %local : ref to i32 to %one : i32
  %ge = wasmssa.ge_si %saved %input : i32 -> i32
  %lt = wasmssa.lt_si %input %saved : i32 -> i32
  %result = wasmssa.select %lt, %ge, %sum : i32
  wasmssa.call @observe(%result) : (i32) -> ()
  wasmssa.return %result : i32
}

// A taken branch_if resumes at the loop header; its false arm branches out of
// both regions and resumes in the function's exit block.
// CHECK-LABEL: wasmssa.func exported @control(
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    wasmssa.block : {
// CHECK-NEXT:      tower_runtime.checkpoint
// CHECK-NEXT:      wasmssa.loop : {
// CHECK-NEXT:        tower_runtime.checkpoint
// CHECK-NEXT:        tower_runtime.charge
// CHECK-NEXT:        %{{.*}} = wasmssa.local_get
// CHECK-NEXT:        tower_runtime.checkpoint
// CHECK-NEXT:        tower_runtime.charge
// CHECK-NEXT:        wasmssa.branch_if {{.*}} to level 0 else ^[[FALSE:bb[0-9]+]]
// CHECK-NEXT:      ^[[FALSE]]:
// CHECK-NEXT:        tower_runtime.checkpoint
// CHECK-NEXT:        tower_runtime.charge
// CHECK-NEXT:        wasmssa.branch to level 1
// CHECK-NEXT:      }> ^[[LOOP_EXIT:bb[0-9]+]]
// CHECK-NEXT:    ^[[LOOP_EXIT]]:
// CHECK-NEXT:      tower_runtime.checkpoint
// CHECK-NEXT:      wasmssa.block_return
// CHECK-NEXT:    }> ^[[OUTER_EXIT:bb[0-9]+]]
// CHECK-NEXT:  ^[[OUTER_EXIT]]:
// CHECK-NEXT:    tower_runtime.checkpoint
// CHECK-NEXT:    tower_runtime.charge
// CHECK-NEXT:    wasmssa.return
wasmssa.func exported @control(%arg: !wasmssa<local ref to i32>) {
  wasmssa.block : {
    wasmssa.loop : {
      %condition = wasmssa.local_get %arg : ref to i32
      wasmssa.branch_if %condition to level 0 else ^fallthrough
    ^fallthrough:
      wasmssa.branch to level 1
    }> ^loop_exit
  ^loop_exit:
    wasmssa.block_return
  }> ^outer_exit
^outer_exit:
  wasmssa.return
}
