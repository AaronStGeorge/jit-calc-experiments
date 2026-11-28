// Turn context-free budget markers into a context SSA chain in raised CFGs.

#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/SymbolTable.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SetVector.h"

namespace mlir::towerRuntime {
#define GEN_PASS_DEF_THREADTOWERRUNTIMECONTEXT
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h.inc"

namespace {
LogicalResult validateContextThreading(func::FuncOp func, ModuleOp module) {
  // Changing a marked definition's signature would break any existing use.
  auto uses = SymbolTable::getSymbolUses(func, module);
  if (!uses)
    return func.emitOpError(
        "cannot determine symbol uses before threading context");
  if (!uses->empty())
    return uses->begin()->getUser()->emitOpError()
           << "references marked function @" << func.getSymName()
           << "; threading context would change its call ABI";

  for (Block &block : func.getBody()) {
    Operation *terminator = block.getTerminator();
    if (!isa<cf::BranchOp, cf::CondBranchOp, func::ReturnOp>(terminator))
      return terminator->emitOpError(
          "unsupported terminator in a marked function");
  }
  return success();
}

LogicalResult threadContext(func::FuncOp func) {
  auto contextType = ContextType::get(func.getContext());
  if (failed(func.insertArgument(0, contextType, {}, func.getLoc())))
    return func.emitError("could not insert TowerRuntime context argument");

  // Set up every destination before rewriting branches, including backedges.
  // Append context to preserve the indices of existing Wasm block arguments.
  for (Block &block : llvm::drop_begin(func.getBody()))
    block.addArgument(contextType, func.getLoc());

  OpBuilder builder(func.getContext());
  for (Block &block : func.getBody()) {
    Value current = block.isEntryBlock() ? block.getArgument(0)
                                         : block.getArguments().back();
    for (Operation &op :
         llvm::make_early_inc_range(block.without_terminator())) {
      if (!isa<ChargeOp, CheckpointOp>(op))
        continue;
      builder.setInsertionPoint(&op);
      if (isa<ChargeOp>(op))
        current = IncrementCountOp::create(builder, op.getLoc(), current);
      else
        current = CheckSwapOp::create(builder, op.getLoc(), current);
      op.erase();
    }

    if (auto branch = dyn_cast<cf::BranchOp>(block.getTerminator())) {
      branch.getDestOperandsMutable().append(current);
    } else if (auto branch =
                   dyn_cast<cf::CondBranchOp>(block.getTerminator())) {
      branch.getTrueDestOperandsMutable().append(current);
      branch.getFalseDestOperandsMutable().append(current);
    }
  }
  return success();
}

class ThreadTowerRuntimeContext
    : public impl::ThreadTowerRuntimeContextBase<ThreadTowerRuntimeContext> {
public:
  void runOnOperation() override {
    ModuleOp module = getOperation();
    llvm::SmallSetVector<func::FuncOp, 4> markedFunctions;
    if (module
            .walk([&](Operation *op) {
              if (!isa<ChargeOp, CheckpointOp>(op))
                return WalkResult::advance();
              auto func = dyn_cast<func::FuncOp>(op->getParentOp());
              if (!func || func->getParentOp() != module.getOperation()) {
                op->emitOpError(
                    "must be directly in a module-level func.func body");
                return WalkResult::interrupt();
              }
              markedFunctions.insert(func);
              return WalkResult::advance();
            })
            .wasInterrupted())
      return signalPassFailure();

    // Validate all functions before changing any signature.
    for (func::FuncOp func : markedFunctions)
      if (failed(validateContextThreading(func, module)))
        return signalPassFailure();
    for (func::FuncOp func : markedFunctions)
      if (failed(threadContext(func)))
        return signalPassFailure();
  }
};
} // namespace
} // namespace mlir::towerRuntime
