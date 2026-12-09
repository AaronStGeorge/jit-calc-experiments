// Give the shared instruction charges stable identities before Wasm raising.
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/Builders.h"

using namespace mlir;

namespace {
struct IdentifyChargesPass
    : PassWrapper<IdentifyChargesPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(IdentifyChargesPass)
  StringRef getArgument() const final { return "srf4-identify-charges"; }
  StringRef getDescription() const final {
    return "Assign function-local identities to shared instruction charges";
  }
  void runOnOperation() override {
    OpBuilder builder(&getContext());
    for (auto function : getOperation().getOps<wasmssa::FuncOp>()) {
      int64_t id = 0;
      // InstrumentWasmBudget already decides which operations cost one. This
      // pass only names those charges; checkpoints and structural operations
      // acquire no identity or cost. IDs describe IR instructions, not bytes.
      function.walk([&](towerRuntime::ChargeOp charge) {
        charge->setAttr("srf4.instruction_id", builder.getI64IntegerAttr(id++));
      });
    }
  }
};
} // namespace

std::unique_ptr<Pass> mlir::srf4::createIdentifyChargesPass() {
  return std::make_unique<IdentifyChargesPass>();
}

void mlir::srf4::registerIdentifyChargesPass() {
  PassRegistration<IdentifyChargesPass>();
}
