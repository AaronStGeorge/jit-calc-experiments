// Declare the TowerRuntime passes for player code.

#ifndef TOWER_RUNTIME_PASS
#define TOWER_RUNTIME_PASS

include "mlir/Pass/PassBase.td"

def InstrumentWasmBudget : Pass<"instrument-wasm-budget", "::mlir::wasmssa::FuncOp"> {
  let summary = "Insert TowerRuntime instruction-budget markers in WasmSSA";
  let dependentDialects = ["::mlir::towerRuntime::TowerRuntimeDialect"];
}

def ShimFunction: Pass<"shim-function", "::mlir::ModuleOp"> {
  let summary = "Generate the native entry point for a player function";
  let description = [{
    The player function must take !tower_runtime.ctx first. Its shim loads
    that context and the packed inputs from pointers, calls the player, and
    writes the results through the output pointer.
  }];
  let dependentDialects = ["LLVM::LLVMDialect"];
  let options = [
    Option<"functionToShim", "function-to-shim", "std::string",
      /*default=*/"\"\"",
      "Create shim function for interacting with C code. Shim function loads tower runtime context from pointer.">,
    Option<"prefix", "prefix", "std::string",
      /*default=*/"\"\"",
      "If specified, modify `functionToShim` with prefix.">,
  ];
}

def ThreadTowerRuntimeContext : Pass<"thread-tower-runtime-context", "::mlir::ModuleOp"> {
  let summary = "Thread a TowerRuntime context through budget markers and CFG edges";
  let dependentDialects = ["::mlir::towerRuntime::TowerRuntimeDialect"];
}

#endif // TOWER_RUNTIME_PASS
