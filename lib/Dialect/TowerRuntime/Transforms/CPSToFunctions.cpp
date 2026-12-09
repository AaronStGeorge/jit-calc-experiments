// Materialize closed CPS blocks as typed functions and transfers as ordinary
// calls.

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/IRMapping.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Pass/Pass.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringMap.h"

using namespace mlir;

namespace {

void callAndReturn(OpBuilder &builder, Location loc, func::FuncOp callee,
                   ValueRange arguments) {
  auto call = func::CallOp::create(builder, loc, callee, arguments);
  func::ReturnOp::create(builder, loc, call.getResults());
}

// Every destination has a function before any edge is translated. In
// particular, a loop backedge is an ordinary call to an existing declaration,
// independent of the order in which blocks occur in the program.
// SymbolTable::insert protects flattened names from collisions with other
// programs and existing functions.
void lowerProgram(towerRuntime::ProgramOp program, SymbolTable &moduleSymbols) {
  auto guestType = program.getFunctionType();
  llvm::StringMap<func::FuncOp> functions;
  for (auto block : program.getBody().front().getOps<towerRuntime::BlockOp>()) {
    auto inputTypes = block.getBody().front().getArgumentTypes();
    auto type = FunctionType::get(program.getContext(), inputTypes,
                                  guestType.getResults());
    auto name = (program.getSymName() + "__" + block.getSymName()).str();
    auto function = func::FuncOp::create(block.getLoc(), name, type);
    function.setPrivate();
    moduleSymbols.insert(function, Block::iterator(program));
    functions.try_emplace(block.getPoint(), function);
  }

  for (auto block : program.getBody().front().getOps<towerRuntime::BlockOp>()) {
    auto function = functions.lookup(block.getPoint());
    IRMapping mapping;
    // Clone the whole isolated implementation before replacing transfers. This
    // preserves internal helper edges, forward block references, and effect
    // order without giving helpers separate native functions or continuations.
    block.getBody().cloneInto(&function.getBody(), mapping);
    SmallVector<Operation *> exits;
    for (Block &body : function.getBody())
      if (isa<towerRuntime::YieldOp, towerRuntime::CondYieldOp,
              towerRuntime::FinishOp>(body.getTerminator()))
        exits.push_back(body.getTerminator());
    for (Operation *terminator : exits) {
      OpBuilder builder(terminator);
      Location loc = terminator->getLoc();
      if (auto yield = dyn_cast<towerRuntime::YieldOp>(terminator)) {
        callAndReturn(builder, loc, functions.lookup(yield.getDest()),
                      yield.getArgs());
      } else if (auto branch =
                     dyn_cast<towerRuntime::CondYieldOp>(terminator)) {
        // Keep calls inside their selected exits. For example:
        //   cond_yield %c, @left(%x : i32), @right(%y : i32)
        // becomes cf.cond_br to separate call-and-return blocks. Executing
        // both calls before selecting a result would run both continuations.
        // test/cps-functions/conditional.test checks the complete output.
        Block *trueExit = new Block();
        Block *falseExit = new Block();
        function.getBody().push_back(trueExit);
        function.getBody().push_back(falseExit);
        cf::CondBranchOp::create(builder, loc, branch.getCondition(), trueExit,
                                 ValueRange{}, falseExit, ValueRange{});
        builder.setInsertionPointToEnd(trueExit);
        callAndReturn(builder, loc, functions.lookup(branch.getTrueDest()),
                      branch.getTrueArgs());
        builder.setInsertionPointToEnd(falseExit);
        callAndReturn(builder, loc, functions.lookup(branch.getFalseDest()),
                      branch.getFalseArgs());
      } else {
        auto finish = cast<towerRuntime::FinishOp>(terminator);
        func::ReturnOp::create(builder, loc, finish.getValues());
      }
      terminator->erase();
    }
  }

  // The wrapper retains the entry signature, including trailing context,
  // even when later points carry fewer arguments or internal i1 predicates.
  auto wrapper =
      func::FuncOp::create(program.getLoc(), program.getSymName(), guestType);
  if (auto visibility = program.getSymVisibilityAttr())
    wrapper.setSymVisibilityAttr(visibility);
  Block *entry = wrapper.addEntryBlock();
  OpBuilder builder = OpBuilder::atBlockEnd(entry);
  callAndReturn(builder, program.getLoc(), functions.lookup(program.getEntry()),
                entry->getArguments());

  auto insertionPoint = std::next(Block::iterator(program));
  moduleSymbols.erase(program);
  moduleSymbols.insert(wrapper, insertionPoint);
}

struct CPSToFunctionsPass
    : PassWrapper<CPSToFunctionsPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(CPSToFunctionsPass)

  StringRef getArgument() const final { return "srf4-cps-to-functions"; }
  StringRef getDescription() const final {
    return "Lower typed CPS blocks to functions and transfers to calls";
  }

  void getDependentDialects(DialectRegistry &registry) const final {
    registry.insert<cf::ControlFlowDialect, func::FuncDialect,
                    towerRuntime::TowerRuntimeDialect>();
  }

  void runOnOperation() final {
    ModuleOp module = getOperation();
    // The dialect verifier establishes closure, destination completeness, and
    // payload/result agreement before any symbol or body is modified. Check it
    // even when the caller has disabled the pass manager's verifier.
    if (failed(verify(module)))
      return signalPassFailure();
    SymbolTable symbols(module);
    for (auto program :
         llvm::make_early_inc_range(module.getOps<towerRuntime::ProgramOp>()))
      lowerProgram(program, symbols);
  }
};

} // namespace

std::unique_ptr<Pass> mlir::srf4::createCPSToFunctionsPass() {
  return std::make_unique<CPSToFunctionsPass>();
}

void mlir::srf4::registerCPSToFunctionsPass() {
  PassRegistration<CPSToFunctionsPass>();
}
