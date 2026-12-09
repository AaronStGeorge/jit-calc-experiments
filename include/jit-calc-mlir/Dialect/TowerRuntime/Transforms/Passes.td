// Declare the TowerRuntime passes for player code.

#ifndef TOWER_RUNTIME_PASS
#define TOWER_RUNTIME_PASS

include "mlir/Pass/PassBase.td"

def InstrumentWasmBudget
    : Pass<"instrument-wasm-budget", "::mlir::wasmssa::FuncOp"> {
  let summary = "Insert TowerRuntime instruction-budget markers in WasmSSA";
  let dependentDialects = ["::mlir::towerRuntime::TowerRuntimeDialect"];
}

def ShimFunction : Pass<"shim-function", "::mlir::ModuleOp"> {
  let summary = "Generate the native entry point for a player function";
  let description = [{
    The player function must take and return !tower_runtime.ctx last. Its shim loads
    that context and the packed inputs from pointers, calls the player, and
    writes the guest results through the output pointer, discarding the final
    context result.
  }];
  let dependentDialects = ["LLVM::LLVMDialect"];
  let options = [Option<
                     "functionToShim", "function-to-shim", "std::string",
                     /*default=*/"\"\"",
                     "Create shim function for interacting with C code. Shim "
                     "function loads tower runtime context from pointer.">,
                 Option<"prefix", "prefix", "std::string",
                        /*default=*/"\"\"",
                        "If specified, modify `functionToShim` with prefix.">,
  ];
}

def ThreadTowerRuntimeContext
    : Pass<"thread-tower-runtime-context", "::mlir::ModuleOp"> {
  let summary = "Thread a TowerRuntime context through raised Wasm functions "
                "and CFG edges";
  let description = [{
    Expects raised Wasm with flat function CFGs and direct guest calls. Every
    definition except a generated initializer receives a trailing context
    argument and result, even when it has no budget markers. Calls and returns
    propagate the current context; branches pass it as the last successor
    operand. External declarations and functions with the initializer attribute
    retain their ABI. Run before generating the native entry shim.
  }];
  let dependentDialects = ["::mlir::towerRuntime::TowerRuntimeDialect"];
  let options = [Option<
      "preserveBudgetMarkers", "preserve-budget-markers", "bool",
      /*default=*/"false",
      "Keep charges and checkpoints for continuation formation; count charges "
      "but leave checkpoint handling to the consumer">];
}

#endif // TOWER_RUNTIME_PASS
