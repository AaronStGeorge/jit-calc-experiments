// Assign and verify scalar continuation words and the trailing context role.

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/Verifier.h"
#include <algorithm>
#include <cstdint>
#include <limits>

using namespace mlir;

namespace {
constexpr uint64_t inlineWords = 2;
constexpr uint64_t maxWords = std::numeric_limits<uint32_t>::max();

struct PointLayout {
  towerRuntime::PointOp point;
  IntegerAttr id;
  ArrayAttr payload;
};

struct ProgramLayout {
  towerRuntime::ProgramOp program;
  IntegerAttr overflow;
  SmallVector<PointLayout> points;
};

FailureOr<ProgramLayout> planProgram(towerRuntime::ProgramOp program) {
  auto inputs = program.getFunctionType().getInputs();
  if (inputs.empty() || !isa<towerRuntime::ContextType>(inputs.back())) {
    program.emitError("native continuation layouts require trailing context");
    return failure();
  }
  OpBuilder builder(program.getContext());
  ProgramLayout plan{program, {}, {}};
  uint64_t overflow = 0;
  for (auto point : program.getBody().front().getOps<towerRuntime::PointOp>()) {
    // Both point count and IDs must fit the descriptor's uint32_t fields.
    if (plan.points.size() == maxWords) {
      point.emitError("native continuation point count exceeds uint32 range");
      return failure();
    }
    SmallVector<Attribute> payload;
    uint64_t words = 0;
    for (Type type : point.getFunctionType().getInputs()) {
      NamedAttrList role;
      if (isa<towerRuntime::ContextType>(type)) {
        role.set("context", builder.getUnitAttr());
      } else {
        if (words == maxWords) {
          point.emitError(
              "native continuation word count exceeds uint32 range");
          return failure();
        }
        role.set("word", builder.getI32IntegerAttr(words));
        ++words;
      }
      payload.push_back(role.getDictionary(program.getContext()));
    }
    overflow =
        std::max(overflow, words > inlineWords ? words - inlineWords : 0);
    plan.points.push_back({point, builder.getI32IntegerAttr(plan.points.size()),
                           builder.getArrayAttr(payload)});
  }
  plan.overflow = builder.getI32IntegerAttr(overflow);
  return plan;
}

LogicalResult planLayouts(ModuleOp module, bool assign) {
  // Validate all logical types and edges before using typed accessors. The same
  // computation serves assignment and native-lowering validation, so edited
  // textual layout attributes cannot change the ABI without being diagnosed.
  if (failed(verify(module)))
    return failure();
  SmallVector<ProgramLayout> plans;
  for (auto program : module.getOps<towerRuntime::ProgramOp>()) {
    auto plan = planProgram(program);
    if (failed(plan))
      return failure();
    plans.push_back(std::move(*plan));
  }
  for (ProgramLayout &plan : plans) {
    if (assign) {
      plan.program->setAttr("srf4.overflow_words", plan.overflow);
      for (PointLayout &point : plan.points) {
        point.point->setAttr("srf4.point_id", point.id);
        point.point->setAttr("srf4.layout", point.payload);
      }
      continue;
    }
    if (plan.program->getAttr("srf4.overflow_words") != plan.overflow)
      return plan.program.emitError(
          "continuation overflow capacity does not match computed layout");
    for (PointLayout &point : plan.points)
      if (point.point->getAttr("srf4.point_id") != point.id ||
          point.point->getAttr("srf4.layout") != point.payload)
        return point.point.emitError(
            "continuation point metadata does not match computed layout");
  }
  return success();
}

// For payload (i32, i32, i1, ctx), scalar positions 0 and 1 are inline and
// position 2 is overflow[0]. Each i1/i32 occupies one zero-extended word;
// context occupies none. test/continuation-layout/words.mlir checks this split
// and repeated planning.
struct PlanContinuationLayoutsPass
    : PassWrapper<PlanContinuationLayoutsPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(PlanContinuationLayoutsPass)
  StringRef getArgument() const final {
    return "srf4-plan-continuation-layouts";
  }
  StringRef getDescription() const final {
    return "Assign scalar words and context roles to CPS points";
  }
  void runOnOperation() override {
    if (failed(planLayouts(getOperation(), /*assign=*/true)))
      signalPassFailure();
  }
};
} // namespace

LogicalResult mlir::srf4::verifyContinuationLayouts(ModuleOp module) {
  return planLayouts(module, /*assign=*/false);
}

std::unique_ptr<Pass> mlir::srf4::createPlanContinuationLayoutsPass() {
  return std::make_unique<PlanContinuationLayoutsPass>();
}

void mlir::srf4::registerPlanContinuationLayoutsPass() {
  PassRegistration<PlanContinuationLayoutsPass>();
}
