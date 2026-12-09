// Declare runtime transformations and scalar continuation passes.
#ifndef TOWER_RUNTIME_TOWERRUNTIMEPASSES_H
#define TOWER_RUNTIME_TOWERRUNTIMEPASSES_H

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/Pass/Pass.h"

namespace mlir {
namespace towerRuntime {
#define GEN_PASS_DECL
#define GEN_PASS_REGISTRATION
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h.inc"
} // namespace towerRuntime
} // namespace mlir

namespace mlir::srf4 {
std::unique_ptr<Pass> createVerifyPromotedLocalsPass();
std::unique_ptr<Pass> createCPSToFunctionsPass();
std::unique_ptr<Pass> createOutlineCPSPass();
std::unique_ptr<Pass> createIdentifyChargesPass();
std::unique_ptr<Pass> createFormInstructionCFGPass();
LogicalResult verifyPromotedLocals(ModuleOp module);
void registerVerifyPromotedLocalsPass();
void registerCPSToFunctionsPass();
void registerOutlineCPSPass();
void registerIdentifyChargesPass();
void registerFormInstructionCFGPass();
} // namespace mlir::srf4

#endif // TOWER_RUNTIME_TOWERRUNTIMEPASSES_H
