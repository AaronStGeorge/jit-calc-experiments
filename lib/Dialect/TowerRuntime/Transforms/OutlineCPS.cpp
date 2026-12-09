// Close flat SSA CFG blocks over transitive live-ins and outline typed CPS
// bodies.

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

LogicalResult outlineFunction(func::FuncOp function) {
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
      builder, loc, function.getSymName(), function.getFunctionType(), "bb0",
      function.getSymVisibilityAttr());
  program.getBody().push_back(new Block());
  builder.setInsertionPointToEnd(&program.getBody().front());

  // Declare every destination before cloning a body, including unreachable
  // blocks. This gives loops stable symbols regardless of source block order.
  llvm::DenseMap<Block *, FlatSymbolRefAttr> points;
  unsigned nextBlock = 0;
  for (Block &block : function.getBody()) {
    std::string name = "bb" + std::to_string(nextBlock++);
    points[&block] = FlatSymbolRefAttr::get(builder.getContext(), name);
    SmallVector<Type> types = llvm::map_to_vector(
        payloads[&block].inputs, [](Value value) { return value.getType(); });
    towerRuntime::PointOp::create(
        builder, loc, name, builder.getFunctionType(types, {}), StringAttr{});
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
  for (Block &block : function.getBody()) {
    builder.setInsertionPointToEnd(&program.getBody().front());
    std::string name = (points[&block].getValue() + "_impl").str();
    auto implementation =
        towerRuntime::BlockOp::create(builder, loc, builder.getStringAttr(name),
                                      points[&block], StringAttr{});
    Block *body = new Block();
    implementation.getBody().push_back(body);
    IRMapping mapping;
    for (Value input : payloads[&block].inputs)
      mapping.map(input, body->addArgument(input.getType(), input.getLoc()));
    builder.setInsertionPointToEnd(body);
    // Clone body operations in source order.
    for (Operation &operation : block.without_terminator())
      builder.clone(operation, mapping);

    Operation *terminator = block.getTerminator();
    auto branch = dyn_cast<BranchOpInterface>(terminator);
    auto edgePayload = [&](unsigned edge) {
      Block *successor = block.getSuccessor(edge);
      auto operands = branch.getSuccessorOperands(edge);
      return llvm::map_to_vector(payloads[successor].inputs, [&](Value input) {
        return mapping.lookup(onEdge(input, successor, operands));
      });
    };
    if (isa<cf::BranchOp>(terminator)) {
      towerRuntime::YieldOp::create(builder, terminator->getLoc(),
                                    points[block.getSuccessor(0)],
                                    edgePayload(0));
    } else if (auto conditional = dyn_cast<cf::CondBranchOp>(terminator)) {
      SmallVector<Value> trueArgs = edgePayload(0), falseArgs = edgePayload(1);
      towerRuntime::CondYieldOp::create(
          builder, terminator->getLoc(),
          mapping.lookup(conditional.getCondition()),
          points[block.getSuccessor(0)], trueArgs,
          points[block.getSuccessor(1)], falseArgs);
    } else {
      auto returnOp = cast<func::ReturnOp>(terminator);
      SmallVector<Value> results =
          llvm::map_to_vector(returnOp.getOperands(), [&](Value value) {
            return mapping.lookup(value);
          });
      towerRuntime::FinishOp::create(builder, terminator->getLoc(), results);
    }
  }
  function.erase();
  return success();
}

struct OutlineCPSPass : PassWrapper<OutlineCPSPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(OutlineCPSPass)
  StringRef getArgument() const final { return "srf4-outline-cps"; }
  StringRef getDescription() const final {
    return "Close SSA CFG blocks over live-ins and outline typed TowerRuntime "
           "CPS";
  }
  void getDependentDialects(DialectRegistry &registry) const override {
    registry.insert<towerRuntime::TowerRuntimeDialect>();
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
