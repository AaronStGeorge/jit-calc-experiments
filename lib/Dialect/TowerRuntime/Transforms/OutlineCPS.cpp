// Close SSA CFG blocks over live-ins and outline basic blocks or source
// instructions.

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/IRMapping.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Interfaces/ControlFlowInterfaces.h"
#include "mlir/Pass/Pass.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVectorExtras.h"

using namespace mlir;

namespace {
struct Payload {
  llvm::DenseSet<Value> external;
  SmallVector<Value> inputs;
};

// A successor block argument denotes a fresh SSA definition. Translate it
// through this particular edge before asking what the predecessor must carry.
// Two successor positions may map to the same predecessor value; they remain
// two payload positions even though predecessor liveness is a set.
Value onEdge(Value input, Block *successor, SuccessorOperands operands) {
  auto argument = dyn_cast<BlockArgument>(input);
  if (argument && argument.getOwner() == successor)
    return operands[argument.getArgNumber()];
  return input;
}

struct Group {
  Block *entry = nullptr;
  towerRuntime::ChargeOp instruction;
  SmallVector<Block *> blocks;
};

bool startsInstruction(Block *block) {
  return !block->empty() && isa<towerRuntime::ChargeOp>(block->front());
}

// Only marked entries are resumable instructions. Shared structural joins may
// occur in several groups; cloning them avoids inventing free program points.
// A source backedge, including one to this group's own entry, is an external
// transfer. All remaining helper edges must form an acyclic graph.
FailureOr<SmallVector<Group>> planGroups(func::FuncOp function) {
  SmallVector<Group> groups;
  if (!function->hasAttr("srf4.instruction_granularity")) {
    for (Block &block : function.getBody()) {
      Group group;
      group.entry = &block;
      group.blocks.push_back(&block);
      groups.push_back(std::move(group));
    }
    return groups;
  }
  if (!function->getAttrOfType<UnitAttr>("srf4.instruction_granularity"))
    return function.emitError(
        "srf4.instruction_granularity must be a unit attribute");
  Block *bootstrap = &function.getBody().front();
  if (startsInstruction(bootstrap))
    return function.emitError(
        "instruction CFG requires a separate administrative entry");
  llvm::DenseSet<int64_t> instructionIds;
  for (Block &block : function.getBody()) {
    for (auto marker : block.getOps<towerRuntime::ChargeOp>()) {
      if (&block.front() != marker.getOperation())
        return marker.emitError(
            "instruction marker must begin a formed CFG block");
      auto id = marker->getAttrOfType<IntegerAttr>("srf4.instruction_id");
      if (!id || !id.getType().isSignlessInteger(64) || id.getInt() < 0)
        return marker.emitError(
            "srf4.instruction_id requires a nonnegative i64");
      if (!instructionIds.insert(id.getInt()).second)
        return marker.emitError("duplicate instruction ID");
    }
  }
  if (instructionIds.empty())
    return function.emitError(
        "instruction CFG requires source instruction markers");
  for (Block &root : function.getBody()) {
    if (&root != bootstrap && !startsInstruction(&root))
      continue;
    Group group;
    group.entry = &root;
    if (&root != bootstrap)
      group.instruction = cast<towerRuntime::ChargeOp>(root.front());
    llvm::DenseSet<Block *> members;
    SmallVector<Block *> worklist{&root};
    while (!worklist.empty()) {
      Block *block = worklist.pop_back_val();
      if (!members.insert(block).second)
        continue;
      for (Block *successor : block->getSuccessors()) {
        if (successor == bootstrap)
          return function.emitError(
              "instruction CFG may not branch to its administrative entry");
        if (!startsInstruction(successor))
          worklist.push_back(successor);
      }
    }
    llvm::DenseMap<Block *, unsigned> incoming;
    for (Block *block : members)
      incoming[block] = 0;
    for (Block *block : members)
      for (Block *successor : block->getSuccessors())
        if (!startsInstruction(successor))
          ++incoming[successor];
    for (auto [block, count] : incoming)
      if (count == 0)
        worklist.push_back(block);
    unsigned visited = 0;
    while (!worklist.empty()) {
      Block *block = worklist.pop_back_val();
      ++visited;
      for (Block *successor : block->getSuccessors())
        if (!startsInstruction(successor) && --incoming[successor] == 0)
          worklist.push_back(successor);
    }
    if (visited != members.size())
      return function.emitError(
          "instruction CFG contains a marker-free helper cycle");
    group.blocks.push_back(&root);
    for (Block &block : function.getBody())
      if (&block != &root && members.contains(&block))
        group.blocks.push_back(&block);
    groups.push_back(std::move(group));
  }
  return groups;
}

LogicalResult formInstructionCFG(func::FuncOp function) {
  // Checkpoints are free control-flow arrivals. Charges alone define the
  // resumable instruction boundaries and survive local promotion.
  function.walk(
      [](towerRuntime::CheckpointOp checkpoint) { checkpoint.erase(); });
  SmallVector<towerRuntime::ChargeOp> markers;
  unsigned coarseBlock = 0;
  bool alreadyFormed = function->hasAttr("srf4.instruction_granularity");
  for (Block &block : function.getBody()) {
    bool first = true;
    for (auto marker : block.getOps<towerRuntime::ChargeOp>()) {
      if (!alreadyFormed) {
        OpBuilder builder(marker);
        marker->setAttr("srf4.coarse_block",
                        builder.getI64IntegerAttr(coarseBlock));
        if (first)
          marker->setAttr("srf4.first_in_coarse_block", builder.getUnitAttr());
      }
      first = false;
      markers.push_back(marker);
    }
    ++coarseBlock;
  }
  if (markers.empty())
    return function.emitError(
        "instruction CFG requires source instruction markers");
  for (auto marker : markers) {
    Block *before = marker->getBlock();
    if (before != &function.getBody().front() &&
        &before->front() == marker.getOperation())
      continue;
    Block *after = before->splitBlock(marker->getIterator());
    OpBuilder builder = OpBuilder::atBlockEnd(before);
    cf::BranchOp::create(builder, marker.getLoc(), after);
  }
  function->setAttr("srf4.instruction_granularity",
                    UnitAttr::get(function.getContext()));
  if (failed(planGroups(function)))
    return failure();
  return success();
}

LogicalResult outlineFunction(func::FuncOp function) {
  auto groups = planGroups(function);
  if (failed(groups))
    return failure();
  bool instructions = function->hasAttr("srf4.instruction_granularity");
  llvm::DenseMap<Block *, Payload> payloads;
  llvm::DenseMap<Value, unsigned> valueOrder;
  unsigned nextValue = 0;
  for (Block &block : function.getBody()) {
    Payload &payload = payloads[&block];
    for (BlockArgument argument : block.getArguments())
      valueOrder[argument] = nextValue++;
    for (Operation &operation : block) {
      for (Value result : operation.getResults())
        valueOrder[result] = nextValue++;
      for (Value operand : operation.getOperands())
        if (operand.getParentBlock() != &block)
          payload.external.insert(operand);
    }
  }

  // Local uses alone miss values needed only after one or more forwarding
  // blocks. Iterate to closure, including loop backedges. A value defined in
  // the predecessor needs no new input there; it will be available after
  // cloning. Original block arguments stay first and retain their exact edge
  // positions.
  bool changed;
  do {
    changed = false;
    for (Block &block : function.getBody()) {
      auto branch = dyn_cast<BranchOpInterface>(block.getTerminator());
      if (!branch)
        continue;
      for (unsigned edge = 0; edge < block.getNumSuccessors(); ++edge) {
        Block *successor = block.getSuccessor(edge);
        auto operands = branch.getSuccessorOperands(edge);
        auto require = [&](Value input) {
          Value incoming = onEdge(input, successor, operands);
          if (incoming.getParentBlock() != &block)
            changed |= payloads[&block].external.insert(incoming).second;
        };
        for (BlockArgument argument : successor->getArguments())
          require(argument);
        // Only a self-edge aliases this set; its external values map to
        // themselves and are already present, so iteration cannot grow it.
        for (Value input : payloads[successor].external)
          require(input);
      }
    }
  } while (changed);

  for (Block &block : function.getBody()) {
    Payload &payload = payloads[&block];
    payload.inputs.append(block.args_begin(), block.args_end());
    SmallVector<Value> ordered(payload.external.begin(),
                               payload.external.end());
    llvm::sort(ordered, [&](Value left, Value right) {
      return valueOrder.lookup(left) < valueOrder.lookup(right);
    });
    llvm::append_range(payload.inputs, ordered);
    bool contextful =
        !function.getArgumentTypes().empty() &&
        isa<towerRuntime::ContextType>(function.getArgumentTypes().back());
    auto isContext = [](Value value) {
      return isa<towerRuntime::ContextType>(value.getType());
    };
    if (llvm::count_if(payload.inputs, isContext) != (contextful ? 1 : 0))
      return function.emitError("each outlined payload must carry exactly the "
                                "program's current context");
    // Threading appends context to the original block arguments, but closure
    // may append additional scalar live-ins after it. Move only context;
    // onEdge still uses original SSA argument indices, not payload positions.
    if (contextful) {
      auto position = llvm::find_if(payload.inputs, isContext);
      Value context = *position;
      payload.inputs.erase(position);
      payload.inputs.push_back(context);
    }
  }

  OpBuilder builder(function);
  Location loc = function.getLoc();
  auto program = towerRuntime::ProgramOp::create(
      builder, loc, function.getSymName(), function.getFunctionType(),
      instructions ? "entry" : "bb0", function.getSymVisibilityAttr());
  if (instructions)
    program->setAttr("srf4.instruction_granularity", builder.getUnitAttr());
  program.getBody().push_back(new Block());
  builder.setInsertionPointToEnd(&program.getBody().front());

  // Declare every destination before cloning a body, including unreachable
  // blocks. This gives loops stable symbols regardless of source block order.
  llvm::DenseMap<Block *, FlatSymbolRefAttr> points;
  unsigned nextBlock = 0;
  for (Group &group : *groups) {
    std::string name =
        instructions
            ? (group.instruction
                   ? "i" + std::to_string(group.instruction
                                              ->getAttrOfType<IntegerAttr>(
                                                  "srf4.instruction_id")
                                              .getInt())
                   : "entry")
            : "bb" + std::to_string(nextBlock++);
    points[group.entry] = FlatSymbolRefAttr::get(builder.getContext(), name);
    SmallVector<Type> types =
        llvm::map_to_vector(payloads[group.entry].inputs,
                            [](Value value) { return value.getType(); });
    auto point = towerRuntime::PointOp::create(
        builder, loc, name, builder.getFunctionType(types, {}), StringAttr{});
    if (group.instruction) {
      auto marker = group.instruction;
      point->setAttr("srf4.instruction_id",
                     marker->getAttr("srf4.instruction_id"));
      for (StringRef attribute :
           {"srf4.coarse_block", "srf4.first_in_coarse_block"})
        if (auto value = marker->getAttr(attribute))
          point->setAttr(attribute, value);
    } else if (instructions) {
      point->setAttr("srf4.administrative", builder.getUnitAttr());
    }
  }

  // Complete example, exercised by test/cps-ir/forward.mlir and its canonical
  // expected output. Although only the final block uses %x, both transfers
  // carry it explicitly into an isolated body:
  //
  // func.func @forward(%x: i32) -> i32 {
  //   cf.br ^middle
  // ^middle:
  //   cf.br ^last
  // ^last:
  //   return %x : i32
  // }
  //
  // tower_runtime.program @forward : (i32) -> i32 entry(@bb0) {
  //   tower_runtime.point @bb0 : (i32) -> ()
  //   tower_runtime.point @bb1 : (i32) -> ()
  //   tower_runtime.point @bb2 : (i32) -> ()
  //   tower_runtime.block @bb0_impl entry(@bb0) {
  //   ^bb0(%x: i32):
  //     tower_runtime.yield @bb1(%x : i32)
  //   }
  //   tower_runtime.block @bb1_impl entry(@bb1) {
  //   ^bb0(%x: i32):
  //     tower_runtime.yield @bb2(%x : i32)
  //   }
  //   tower_runtime.block @bb2_impl entry(@bb2) {
  //   ^bb0(%x: i32):
  //     tower_runtime.finish %x : i32
  //   }
  // }
  // A charged operation may expand into a small CFG. Its helpers stay inside
  // one isolated implementation.
  // Each helper uses the same closed payload computed above, so internal and
  // external edges share exactly the same positional operand mapping.
  for (Group &group : *groups) {
    builder.setInsertionPointToEnd(&program.getBody().front());
    std::string name = (points[group.entry].getValue() + "_impl").str();
    auto implementation =
        towerRuntime::BlockOp::create(builder, loc, builder.getStringAttr(name),
                                      points[group.entry], StringAttr{});
    llvm::DenseMap<Block *, Block *> bodies;
    for (Block *source : group.blocks) {
      auto *body = new Block();
      implementation.getBody().push_back(body);
      for (Value input : payloads[source].inputs)
        body->addArgument(input.getType(), input.getLoc());
      bodies[source] = body;
    }
    for (Block *source : group.blocks) {
      IRMapping mapping;
      mapping.map(payloads[source].inputs, bodies[source]->getArguments());
      builder.setInsertionPointToEnd(bodies[source]);
      // Preserve charge markers and scalar computations in source order.
      for (Operation &operation : source->without_terminator())
        if (!isa<towerRuntime::CheckpointOp>(operation))
          builder.clone(operation, mapping);

      Operation *terminator = source->getTerminator();
      auto branch = dyn_cast<BranchOpInterface>(terminator);
      auto edgePayload = [&](unsigned edge) {
        Block *successor = source->getSuccessor(edge);
        auto operands = branch.getSuccessorOperands(edge);
        return llvm::map_to_vector(
            payloads[successor].inputs, [&](Value input) {
              return mapping.lookup(onEdge(input, successor, operands));
            });
      };
      auto internal = [&](unsigned edge) {
        Block *successor = source->getSuccessor(edge);
        return instructions && !points.contains(successor);
      };
      auto emitYield = [&](unsigned edge, ValueRange arguments) {
        towerRuntime::YieldOp::create(builder, terminator->getLoc(),
                                      points[source->getSuccessor(edge)],
                                      arguments);
      };
      if (isa<cf::BranchOp>(terminator)) {
        auto arguments = edgePayload(0);
        if (internal(0))
          cf::BranchOp::create(builder, terminator->getLoc(),
                               bodies[source->getSuccessor(0)], arguments);
        else
          emitYield(0, arguments);
      } else if (auto conditional = dyn_cast<cf::CondBranchOp>(terminator)) {
        SmallVector<Value> trueArgs = edgePayload(0),
                           falseArgs = edgePayload(1);
        Value condition = mapping.lookup(conditional.getCondition());
        if (!internal(0) && !internal(1)) {
          towerRuntime::CondYieldOp::create(
              builder, terminator->getLoc(), condition,
              points[source->getSuccessor(0)], trueArgs,
              points[source->getSuccessor(1)], falseArgs);
          continue;
        }
        // A mixed edge uses a local exit block for the external transfer. Only
        // the selected arm executes, and helpers never become runnable points.
        Block *exits[2];
        for (unsigned edge = 0; edge < 2; ++edge) {
          exits[edge] =
              internal(edge) ? bodies[source->getSuccessor(edge)] : new Block();
          if (!internal(edge))
            implementation.getBody().push_back(exits[edge]);
        }
        cf::CondBranchOp::create(
            builder, terminator->getLoc(), condition, exits[0],
            internal(0) ? ValueRange(trueArgs) : ValueRange{}, exits[1],
            internal(1) ? ValueRange(falseArgs) : ValueRange{});
        for (unsigned edge = 0; edge < 2; ++edge)
          if (!internal(edge)) {
            builder.setInsertionPointToEnd(exits[edge]);
            emitYield(edge,
                      edge == 0 ? ValueRange(trueArgs) : ValueRange(falseArgs));
          }
      } else {
        auto returnOp = cast<func::ReturnOp>(terminator);
        SmallVector<Value> results =
            llvm::map_to_vector(returnOp.getOperands(), [&](Value value) {
              return mapping.lookup(value);
            });
        towerRuntime::FinishOp::create(builder, terminator->getLoc(), results);
      }
    }
  }

  function.erase();
  return success();
}

// Splitting precedes outlining so the prepared stage exposes source boundaries.
// For example, a promoted local.get may leave only two adjacent charges. This
// pass still forms two blocks, keeping the first instruction's empty action:
//
//   charge {srf4.instruction_id = 0 : i64}
//   charge {srf4.instruction_id = 1 : i64}
//   return %x : i32
// becomes an administrative entry followed by one block per charge, even
// though the first block has no computation. Checkpoints contribute no point.
struct FormInstructionCFGPass
    : PassWrapper<FormInstructionCFGPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(FormInstructionCFGPass)
  StringRef getArgument() const final { return "srf4-form-instruction-cfg"; }
  StringRef getDescription() const final {
    return "Split at preserved Wasm instructions and validate helper CFGs";
  }
  void getDependentDialects(DialectRegistry &registry) const override {
    registry
        .insert<cf::ControlFlowDialect, towerRuntime::TowerRuntimeDialect>();
  }
  void runOnOperation() override {
    if (failed(srf4::verifyPromotedLocals(getOperation())))
      return signalPassFailure();
    for (auto function : getOperation().getOps<func::FuncOp>())
      if (failed(formInstructionCFG(function)))
        return signalPassFailure();
  }
};

struct OutlineCPSPass : PassWrapper<OutlineCPSPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(OutlineCPSPass)
  StringRef getArgument() const final { return "srf4-outline-cps"; }
  StringRef getDescription() const final {
    return "Close SSA CFG blocks over live-ins and outline typed TowerRuntime "
           "CPS";
  }
  void getDependentDialects(DialectRegistry &registry) const override {
    registry
        .insert<cf::ControlFlowDialect, towerRuntime::TowerRuntimeDialect>();
  }
  void runOnOperation() override {
    if (failed(srf4::verifyPromotedLocals(getOperation())))
      return signalPassFailure();
    for (auto function :
         llvm::make_early_inc_range(getOperation().getOps<func::FuncOp>()))
      if (failed(outlineFunction(function)))
        return signalPassFailure();
    if (failed(verify(getOperation())))
      signalPassFailure();
  }
};
} // namespace

std::unique_ptr<Pass> mlir::srf4::createOutlineCPSPass() {
  return std::make_unique<OutlineCPSPass>();
}
void mlir::srf4::registerOutlineCPSPass() {
  PassRegistration<OutlineCPSPass>();
}

std::unique_ptr<Pass> mlir::srf4::createFormInstructionCFGPass() {
  return std::make_unique<FormInstructionCFGPass>();
}
void mlir::srf4::registerFormInstructionCFGPass() {
  PassRegistration<FormInstructionCFGPass>();
}
