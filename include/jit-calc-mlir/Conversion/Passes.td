//===-- Passes.td - Conversion pass definition file --------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef JIT_CALC_EXPERIMENTS_CONVERSION_PASSES
#define JIT_CALC_EXPERIMENTS_CONVERSION_PASSES

include "mlir/Pass/PassBase.td"

//===----------------------------------------------------------------------===//
// TowerRuntimeToLLVM
//===----------------------------------------------------------------------===//

def TowerRuntimeToLLVMConversionPass : Pass<"convert-tower-runtime-to-llvm", "ModuleOp"> {
  let summary = "Convert TowerRuntime dialect to LLVM dialect";
  let description = [{
    This pass converts supported TowerRuntime ops to LLVM dialect instructions.
  }];
  let dependentDialects = [
    "LLVM::LLVMDialect",
    "scf::SCFDialect",
  ];
}

def RaiseMeteredWasm : Pass<"raise-metered-wasm", "::mlir::ModuleOp"> {
  let summary = "Raise WasmSSA to standard dialects while preserving budget markers";
  let dependentDialects = [
    "::mlir::arith::ArithDialect",
    "::mlir::cf::ControlFlowDialect",
    "::mlir::func::FuncDialect",
    "::mlir::math::MathDialect",
    "::mlir::memref::MemRefDialect",
    "::mlir::towerRuntime::TowerRuntimeDialect",
  ];
}

#endif // JIT_CALC_EXPERIMENTS_CONVERSION_PASSES
