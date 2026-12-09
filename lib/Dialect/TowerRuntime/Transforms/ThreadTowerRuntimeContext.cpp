// Thread budget context through raised Wasm calls and control flow.

#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Interfaces/ControlFlowInterfaces.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/TypeSwitch.h"

namespace mlir::towerRuntime {
#define GEN_PASS_DEF_THREADTOWERRUNTIMECONTEXT
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h.inc"

namespace {
// This pass runs on raised Wasm: definitions are guest functions even when
// their bodies have no budget markers. Imports keep their host ABI, and the
// raiser's generated initializers keep the () -> () ABI used at module startup.
bool isGuestFunction(func::FuncOp func) {
  return func && !func.isExternal() && !func->hasAttr("initializer");
}

LogicalResult threadContext(func::FuncOp func, SymbolTable &symbols,
                            bool preserveBudgetMarkers) {
  auto contextType = ContextType::get(func.getContext());

  // Set up every destination before rewriting branches, including backedges.
  // Append context to preserve the indices of existing Wasm block arguments.
  for (Block &block : llvm::drop_begin(func.getBody()))
    block.addArgument(contextType, func.getLoc());

  OpBuilder builder(func.getContext());
  for (Block &block : func.getBody()) {
    Value current = block.getArguments().back();
    for (Operation &op :
         llvm::make_early_inc_range(block.without_terminator())) {
      builder.setInsertionPoint(&op);
      llvm::TypeSwitch<Operation *>(&op)
          .Case<func::CallOp>([&](func::CallOp call) {
            auto callee = symbols.lookup<func::FuncOp>(call.getCallee());
            if (!isGuestFunction(callee))
              return;

            // The context is an SSA value, not shared mutable storage. Continue
            // with the callee's returned context so its charges and any count
            // reset after suspension reach the caller's next checkpoint.
            //
            // Before:
            //   %result = func.call @step(%x) : (i32) -> i32
            //   tower_runtime.checkpoint
            // After:
            //   %result, %next = func.call @step(%x, %ctx)
            //       : (i32, !tower_runtime.ctx) -> (i32, !tower_runtime.ctx)
            //   %checked = tower_runtime.check_swap %next : !tower_runtime.ctx
            SmallVector<Value> args(call.getOperands());
            args.push_back(current);
            auto replacement =
                func::CallOp::create(builder, call.getLoc(), callee, args);
            call.replaceAllUsesWith(replacement.getResults().drop_back());
            current = replacement.getResults().back();
            call.erase();
          })
          .Case<ChargeOp>([&](ChargeOp charge) {
            // A continuation starts at the charge, before its context update.
            // SRF4 keeps this boundary through local promotion and grouping.
            if (preserveBudgetMarkers)
              builder.setInsertionPointAfter(charge);
            current =
                IncrementCountOp::create(builder, charge.getLoc(), current);
            if (!preserveBudgetMarkers)
              charge.erase();
          })
          .Case<CheckpointOp>([&](CheckpointOp checkpoint) {
            if (preserveBudgetMarkers)
              return;
            current =
                CheckSwapOp::create(builder, checkpoint.getLoc(), current);
            checkpoint.erase();
          });
    }

    Operation *terminator = block.getTerminator();
    if (auto branch = dyn_cast<BranchOpInterface>(terminator)) {
      // Forward context on every edge, preserving each edge's own operands.
      // This handles br, cond_br, and every switch case, including default:
      //
      // Before:
      //   cf.switch %flag : i32, [default: ^exit(%x : i32),
      //                          0: ^exit(%y : i32)]
      //   ^exit(%value: i32):
      // After:
      //   cf.switch %flag : i32,
      //       [default: ^exit(%x, %ctx : i32, !tower_runtime.ctx),
      //        0: ^exit(%y, %ctx : i32, !tower_runtime.ctx)]
      //   ^exit(%value: i32, %incoming: !tower_runtime.ctx):
      for (unsigned i = 0; i < terminator->getNumSuccessors(); ++i)
        branch.getSuccessorOperands(i).append(current);
    } else if (isa<func::ReturnOp>(terminator)) {
      terminator->insertOperands(terminator->getNumOperands(), current);
    } else {
      return terminator->emitOpError("expected a CFG branch or func.return");
    }
  }
  return success();
}

class ThreadTowerRuntimeContext
    : public impl::ThreadTowerRuntimeContextBase<ThreadTowerRuntimeContext> {
public:
  using Base = impl::ThreadTowerRuntimeContextBase<ThreadTowerRuntimeContext>;
  using Base::Base;

  void runOnOperation() override {
    ModuleOp module = getOperation();
    SmallVector<func::FuncOp> guestFunctions;
    for (auto func : module.getOps<func::FuncOp>())
      if (isGuestFunction(func))
        guestFunctions.push_back(func);

    // Give all functions their final signatures before rewriting calls, so
    // forward calls and recursion do not depend on definition order. Context
    // is the last argument and result, preserving all guest value indices.
    auto contextType = ContextType::get(module.getContext());
    for (func::FuncOp func : guestFunctions)
      if (failed(func.insertArgument(func.getNumArguments(), contextType, {},
                                     func.getLoc())) ||
          failed(func.insertResult(func.getNumResults(), contextType, {}))) {
        func.emitOpError(
            "could not insert TowerRuntime context argument/result");
        return signalPassFailure();
      }
    SymbolTable symbols(module);
    for (func::FuncOp func : guestFunctions)
      if (failed(threadContext(func, symbols, preserveBudgetMarkers)))
        return signalPassFailure();
  }
};
} // namespace
} // namespace mlir::towerRuntime
