// CPS invariants must reject malformed hand-authored programs before lowering.
// RUN: jit-calc-opt %s --split-input-file --verify-diagnostics

module {
  tower_runtime.program @unknown : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      // expected-error @+1 {{unknown point @missing}}
      tower_runtime.yield @missing(%x : i32)
    }
  }
}

// -----

module {
  tower_runtime.program @arity : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.point @exit : (i32, i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      // expected-error @+1 {{payload types do not match point @exit}}
      tower_runtime.yield @exit(%x : i32)
    }
    tower_runtime.block @done entry(@exit) {
    ^bb0(%x: i32, %y: i32):
      tower_runtime.finish %x : i32
    }
  }
}

// -----

module {
  tower_runtime.program @type : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.point @exit : (i1) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      // expected-error @+1 {{payload types do not match point @exit}}
      tower_runtime.yield @exit(%x : i32)
    }
    tower_runtime.block @done entry(@exit) {
    ^bb0(%flag: i1):
      %result = arith.extui %flag : i1 to i32
      tower_runtime.finish %result : i32
    }
  }
}

// -----

module {
  tower_runtime.program @finish : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      %flag = arith.constant true
      // expected-error @+1 {{finish types do not match the program results}}
      tower_runtime.finish %flag : i1
    }
  }
}

// -----

module {
  tower_runtime.program @duplicate : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @first entry(@entry) {
    ^bb0(%x: i32):
      tower_runtime.finish %x : i32
    }
    // expected-error @+1 {{duplicate implementation of point @entry}}
    tower_runtime.block @second entry(@entry) {
    ^bb0(%x: i32):
      tower_runtime.finish %x : i32
    }
  }
}

// -----

module {
  tower_runtime.program @unimplemented : (i32) -> i32 entry(@entry) {
    // expected-error @+1 {{has no block implementation}}
    tower_runtime.point @entry : (i32) -> ()
  }
}

// -----

module {
  // expected-error @+1 {{payload types do not match point @entry}}
  tower_runtime.program @entry_mismatch : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : () -> ()
    tower_runtime.block @impl entry(@entry) {
      %zero = arith.constant 0 : i32
      tower_runtime.finish %zero : i32
    }
  }
}

// -----

module {
  tower_runtime.program @body_mismatch : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    // expected-error @+1 {{payload types do not match point @entry}}
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i1):
      %result = arith.extui %x : i1 to i32
      tower_runtime.finish %result : i32
    }
  }
}

// -----

module {
  tower_runtime.program @capture : (i32) -> i32 entry(@entry) {
    %outside = arith.constant 0 : i32
    tower_runtime.point @entry : (i32) -> ()
    // expected-note @+1 {{required by region isolation constraints}}
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      // expected-error @+1 {{using value defined outside the region}}
      tower_runtime.finish %outside : i32
    }
  }
}

// -----

module {
  tower_runtime.program @division : (i32, i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32, i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32, %y: i32):
      // expected-error @+1 {{CPS bodies require supported regionless, trap-free scalar computations}}
      %q = arith.divsi %x, %y : i32
      tower_runtime.finish %q : i32
    }
  }
}

// -----

module {
  tower_runtime.program @nested : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      %flag = arith.constant true
      // expected-error @+1 {{CPS bodies require supported regionless, trap-free scalar computations}}
      %result = scf.if %flag -> i32 {
        scf.yield %x : i32
      } else {
        scf.yield %x : i32
      }
      tower_runtime.finish %result : i32
    }
  }
}

// -----

module {
  tower_runtime.program @wrong_terminator : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    // expected-error @+1 {{requires yield, cond_yield, or finish as its terminator}}
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      func.return %x : i32
    }
  }
}

// -----

module {
  tower_runtime.program @first_program : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      // expected-error @+1 {{unknown point @other}}
      tower_runtime.yield @other(%x : i32)
    }
  }
  tower_runtime.program @second_program : (i32) -> i32 entry(@other) {
    tower_runtime.point @other : (i32) -> ()
    tower_runtime.block @impl entry(@other) {
    ^bb0(%x: i32):
      tower_runtime.finish %x : i32
    }
  }
}

// -----

module {
  tower_runtime.program @conditional : (i32) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i32) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      %flag = arith.constant true
      // expected-error @+1 {{payload types do not match point @entry}}
      tower_runtime.cond_yield %flag, @entry(%x : i32), @entry()
    }
  }
}

// -----

module {
  // expected-error @+1 {{requires an i32-input, single-i32-result guest signature}}
  tower_runtime.program @wide_guest : (i64) -> i32 entry(@entry) {
    tower_runtime.point @entry : (i64) -> ()
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i64):
      %zero = arith.constant 0 : i32
      tower_runtime.finish %zero : i32
    }
  }
}

// -----

module {
  tower_runtime.program @point_results : (i32) -> i32 entry(@entry) {
    // expected-error @+1 {{point types declare inputs only; results belong to the program}}
    tower_runtime.point @entry : (i32) -> i32
    tower_runtime.block @impl entry(@entry) {
    ^bb0(%x: i32):
      tower_runtime.finish %x : i32
    }
  }
}

// -----

// expected-error@+1 {{requires an i32-input, single-i32-result guest signature}}
tower_runtime.program @guest_memory : (memref<8xi8>) -> i32 entry(@entry) {}

// -----

tower_runtime.program @unpromoted_local : (i32) -> i32 entry(@entry) {
  tower_runtime.point @entry : (i32) -> ()
  tower_runtime.block @impl entry(@entry) {
  ^bb0(%value: i32):
    // expected-error@+1 {{CPS bodies require supported regionless, trap-free scalar computations}}
    %local = memref.alloca() : memref<i32>
    tower_runtime.finish %value : i32
  }
}
