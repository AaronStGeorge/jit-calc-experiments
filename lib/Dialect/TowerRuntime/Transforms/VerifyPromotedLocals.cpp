// Check that local promotion leaves no memref operations or SSA values.

#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/IR/BuiltinTypes.h"
#include "llvm/ADT/STLExtras.h"

using namespace mlir;

namespace {
struct VerifyPromotedLocalsPass
    : PassWrapper<VerifyPromotedLocalsPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(VerifyPromotedLocalsPass)
  StringRef getArgument() const final { return "srf4-verify-promoted-locals"; }
  StringRef getDescription() const final {
    return "Require local memory slots to be promoted to SSA";
  }
  void runOnOperation() override {
    if (failed(srf4::verifyPromotedLocals(getOperation())))
      signalPassFailure();
  }
};
} // namespace

LogicalResult mlir::srf4::verifyPromotedLocals(ModuleOp module) {
  auto hasMemRef = [](auto types) {
    return llvm::any_of(types,
                        [](Type type) { return isa<BaseMemRefType>(type); });
  };
  WalkResult result = module.walk([&](Operation *op) {
    bool remaining = op->getName().getDialectNamespace() == "memref" ||
                     hasMemRef(op->getOperandTypes()) ||
                     hasMemRef(op->getResultTypes());
    for (Region &region : op->getRegions())
      for (Block &block : region)
        remaining |= hasMemRef(block.getArgumentTypes());
    if (remaining) {
      op->emitError("unpromoted memref operation or value remains");
      return WalkResult::interrupt();
    }
    return WalkResult::advance();
  });
  return failure(result.wasInterrupted());
}

std::unique_ptr<Pass> mlir::srf4::createVerifyPromotedLocalsPass() {
  return std::make_unique<VerifyPromotedLocalsPass>();
}
void mlir::srf4::registerVerifyPromotedLocalsPass() {
  PassRegistration<VerifyPromotedLocalsPass>();
}
