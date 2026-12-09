// Plan bounded high blocks from canonical fine points without changing
// payloads.

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/Verifier.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringMap.h"
#include <cstdint>
#include <limits>

using namespace mlir;

namespace {
struct HighPlan {
  towerRuntime::ProgramOp program;
  SmallVector<std::pair<towerRuntime::PointOp, ArrayAttr>> points;
};

FailureOr<HighPlan> planProgram(towerRuntime::ProgramOp program) {
  if (!program->hasAttr("srf4.instruction_granularity")) {
    program.emitError("high-block planning requires instruction granularity");
    return failure();
  }
  llvm::StringMap<towerRuntime::PointOp> points;
  llvm::StringMap<towerRuntime::BlockOp> implementations;
  llvm::DenseMap<int64_t, towerRuntime::PointOp> groups, firstPoints;
  for (auto block : program.getBody().front().getOps<towerRuntime::BlockOp>())
    implementations[block.getPoint()] = block;
  for (auto point : program.getBody().front().getOps<towerRuntime::PointOp>()) {
    points[point.getSymName()] = point;
    Attribute rawCoarse = point->getAttr("srf4.coarse_block");
    Attribute first = point->getAttr("srf4.first_in_coarse_block");
    if (point->hasAttr("srf4.administrative")) {
      if (rawCoarse || first) {
        point.emitError("administrative points cannot carry coarse identity");
        return failure();
      }
      continue;
    }
    auto coarse = dyn_cast_or_null<IntegerAttr>(rawCoarse);
    if (!coarse || !coarse.getType().isSignlessInteger(64) ||
        coarse.getInt() < 0 || (first && !isa<UnitAttr>(first))) {
      point.emitError("high-block planning requires a nonnegative i64 coarse "
                      "block and an optional unit first-in-coarse flag");
      return failure();
    }
    groups.try_emplace(coarse.getInt(), point);
    if (first && !firstPoints.try_emplace(coarse.getInt(), point).second) {
      point.emitError("coarse block has more than one first point");
      return failure();
    }
  }
  for (auto [coarse, point] : groups)
    if (!firstPoints.contains(coarse)) {
      point.emitError("coarse block has no first point");
      return failure();
    }

  OpBuilder builder(program.getContext());
  HighPlan plan{program, {}};
  for (auto point : program.getBody().front().getOps<towerRuntime::PointOp>()) {
    SmallVector<Attribute> chain;
    if (point->hasAttr("srf4.first_in_coarse_block")) {
      auto coarse = point->getAttr("srf4.coarse_block");
      llvm::DenseSet<Operation *> visited;
      auto current = point;
      while (visited.insert(current.getOperation()).second) {
        auto body = implementations.lookup(current.getSymName());
        if (chain.size() == std::numeric_limits<uint32_t>::max()) {
          point.emitError("high-block cost exceeds uint32 range");
          return failure();
        }
        chain.push_back(
            FlatSymbolRefAttr::get(builder.getContext(), current.getSymName()));
        // Every nonfinal member executes exactly one unconditional transfer
        // to the next member. A final conditional/finish/helper CFG remains
        // intact, and all its exits return to ordinary dispatch or completion.
        if (!llvm::hasSingleElement(body.getBody()))
          break;
        auto yield = dyn_cast<towerRuntime::YieldOp>(
            body.getBody().front().getTerminator());
        if (!yield)
          break;
        auto next = points.lookup(yield.getDest());
        if (next->getAttr("srf4.coarse_block") != coarse ||
            next->hasAttr("srf4.first_in_coarse_block"))
          break;
        // Repeated interior points also end the chain. Only the designated
        // next edge is internalized; the final backedge stays external.
        current = next;
      }
    }
    ArrayAttr high;
    if (chain.size() >= 2)
      high = builder.getArrayAttr(chain);
    plan.points.emplace_back(point, high);
  }
  return plan;
}

LogicalResult planHighBlocks(ModuleOp module, bool assign) {
  if (failed(verify(module)))
    return failure();
  SmallVector<HighPlan> plans;
  for (auto program : module.getOps<towerRuntime::ProgramOp>()) {
    auto plan = planProgram(program);
    if (failed(plan))
      return failure();
    plans.push_back(std::move(*plan));
  }
  auto planned = UnitAttr::get(module.getContext());
  for (HighPlan &plan : plans) {
    if (assign)
      plan.program->setAttr("srf4.high_planned", planned);
    else if (plan.program->getAttr("srf4.high_planned") != planned)
      return plan.program.emitError(
          "missing or invalid high-block plan marker");
    for (auto [point, high] : plan.points) {
      if (assign) {
        if (high)
          point->setAttr("srf4.high_chain", high);
        else
          point->removeAttr("srf4.high_chain");
      } else if (point->getAttr("srf4.high_chain") != high) {
        return point.emitError("high chain does not match the computed plan");
      }
    }
  }
  return success();
}

// In chains.mlir's @linear, the @i1 point changes as shown below. These
// excerpts omit its source/layout attributes, which remain identical before and
// after. Before:
//   tower_runtime.point @i1 : (i32, !tower_runtime.ctx) -> ()
// After:
//   tower_runtime.point @i1 : (i32, !tower_runtime.ctx) -> ()
//       {srf4.high_chain = [@i1, @i3, @i5, @i6]}
// Four units run one high block; two units resume at @i5 with its original fine
// layout and no high entry of its own. The CPS verifier permits only trap-free
// scalar bodies. The fixture checks bounded chains and idempotence.
struct PlanHighBlocksPass
    : PassWrapper<PlanHighBlocksPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(PlanHighBlocksPass)
  StringRef getArgument() const final { return "srf4-plan-high-blocks"; }
  StringRef getDescription() const final {
    return "Plan bounded high variants from canonical instruction points";
  }
  void runOnOperation() override {
    if (failed(planHighBlocks(getOperation(), /*assign=*/true)))
      signalPassFailure();
  }
};
} // namespace

LogicalResult mlir::srf4::verifyHighBlocks(ModuleOp module) {
  return planHighBlocks(module, /*assign=*/false);
}

std::unique_ptr<Pass> mlir::srf4::createPlanHighBlocksPass() {
  return std::make_unique<PlanHighBlocksPass>();
}

void mlir::srf4::registerPlanHighBlocksPass() {
  PassRegistration<PlanHighBlocksPass>();
}
