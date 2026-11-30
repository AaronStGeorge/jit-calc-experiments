// Apply TowerRuntime's budget policy before WasmSSA raising expands the CFG.

#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/Builders.h"
#include "llvm/ADT/STLExtras.h"

namespace mlir::towerRuntime {
#define GEN_PASS_DEF_INSTRUMENTWASMBUDGET
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h.inc"

namespace {
class InstrumentWasmBudget
    : public impl::InstrumentWasmBudgetBase<InstrumentWasmBudget> {
public:
  using Base::Base;

  void runOnOperation() override {
    OpBuilder builder(&getContext());
    // Visit nested blocks first and advance before inserting markers so the
    // walk never instruments the markers it just added.
    getOperation().walk<WalkOrder::PostOrder>([&](Block *block) {
      for (Operation &op : llvm::make_early_inc_range(*block)) {
        if (isa<wasmssa::LocalOp, wasmssa::BlockOp, wasmssa::LoopOp,
                wasmssa::BlockReturnOp>(&op))
          continue;

        builder.setInsertionPoint(&op);
        ChargeOp::create(builder, op.getLoc());
        // A terminator can't be followed by a checkpoint here. A transfer
        // checks at its destination; a function return finishes the invocation.
        if (!op.hasTrait<OpTrait::IsTerminator>()) {
          builder.setInsertionPointAfter(&op);
          CheckpointOp::create(builder, op.getLoc());
        }
      }

      // Cover function entry and control-flow arrivals, including backedges.
      builder.setInsertionPointToStart(block);
      CheckpointOp::create(builder, block->front().getLoc());
    });
  }
};
} // namespace
} // namespace mlir::towerRuntime
