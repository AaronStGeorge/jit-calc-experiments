// Lower Fibonacci CFG/CPS functions and value contexts to native LLVM IR.

#include "jit-calc-mlir/Conversion/TowerRuntimeToLLVM/TowerRuntimeToLLVM.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeTypes.h"
#include "mlir/Conversion/ArithToLLVM/ArithToLLVM.h"
#include "mlir/Conversion/ControlFlowToLLVM/ControlFlowToLLVM.h"
#include "mlir/Conversion/FuncToLLVM/ConvertFuncToLLVM.h"
#include "mlir/Conversion/LLVMCommon/ConversionTarget.h"
#include "mlir/Conversion/LLVMCommon/TypeConverter.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/Pass/Pass.h"
#include "mlir/Transforms/DialectConversion.h"

using namespace mlir;

// Charge/checkpoint markers have served their grouping purpose. Context
// increments are already explicit; checkpoints carry no additional charge.
static void eraseInstructionMarkers(ModuleOp module) {
  SmallVector<Operation *> markers;
  module.walk([&](Operation *op) {
    if (isa<towerRuntime::ChargeOp, towerRuntime::CheckpointOp>(op))
      markers.push_back(op);
  });
  for (Operation *marker : markers)
    marker->erase();
}

namespace {
// Native CPS uses ordinary Func calls only as a type-conversion bridge. Once
// their signatures are concrete, every tagged cycle edge must be the exact
// same void ABI and immediately return. Host entry calls retain their ordinary
// call behavior.
// For example, after standard type conversion a tagged void transfer
//   llvm.call @dispatch(%inv, %point, %overflow, %a, %b, %ctx)
//       {srf4.musttail} : (!llvm.ptr, i32, !llvm.ptr, i32, i32,
//                         !llvm.struct<(ptr, i64)>) -> ()
//   llvm.return
// becomes the same call with a mandatory tail-call kind:
//   llvm.call musttail @dispatch(%inv, %point, %overflow, %a, %b, %ctx)
//       : (!llvm.ptr, i32, !llvm.ptr, i32, i32,
//          !llvm.struct<(ptr, i64)>) -> ()
//   llvm.return
LogicalResult finalizeNativeTransfers(ModuleOp module) {
  auto hasAttributes = [](ArrayAttr attributes) {
    return attributes && llvm::any_of(attributes, [](Attribute attribute) {
             return !cast<DictionaryAttr>(attribute).empty();
           });
  };
  auto result = module.walk([&](LLVM::CallOp call) -> WalkResult {
    if (!call->hasAttr("srf4.musttail"))
      return WalkResult::advance();
    auto function = call->getParentOfType<LLVM::LLVMFuncOp>();
    auto ret = dyn_cast_or_null<LLVM::ReturnOp>(call->getNextNode());
    if (!function || !function->hasAttr("srf4.native_step") || !ret ||
        ret.getNumOperands() || call.getNumResults() || function.isVarArg() ||
        function.getFunctionType() != call.getCalleeFunctionType() ||
        function.getCConv() != call.getCConv() ||
        hasAttributes(function.getArgAttrsAttr()) ||
        hasAttributes(function.getResAttrsAttr()) ||
        hasAttributes(call.getArgAttrsAttr()) ||
        hasAttributes(call.getResAttrsAttr())) {
      call.emitError(
          "native transfer requires the same void ABI and an immediate return");
      return WalkResult::interrupt();
    }
    call.setTailCallKind(LLVM::TailCallKind::MustTail);
    call->removeAttr("srf4.musttail");
    return WalkResult::advance();
  });
  return failure(result.wasInterrupted());
}

struct LowerIncrement : OpConversionPattern<towerRuntime::IncrementCountOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(towerRuntime::IncrementCountOp op, OpAdaptor adaptor,
                  ConversionPatternRewriter &rewriter) const override {
    // Context matches Continuation.h: {instance pointer, observation count}.
    // Updating a value cannot change another use of its input. For example:
    //
    //   %next = tower_runtime.increment_count %old : !tower_runtime.ctx
    //   return %old, %next : !tower_runtime.ctx, !tower_runtime.ctx
    //
    // retains the original first result after lowering:
    //
    //   %count = llvm.extractvalue %old[1] : !llvm.struct<(ptr, i64)>
    //   %one = llvm.mlir.constant(1 : i64) : i64
    //   %sum = llvm.add %count, %one : i64
    //   %next = llvm.insertvalue %sum, %old[1] : !llvm.struct<(ptr, i64)>
    //
    // The ordinary add wraps modulo 2^64, with no overflow promises. Field zero
    // is preserved and no host memory is written. context-values.test checks
    // that the returned aggregate still contains both %old and %next.
    Location loc = op.getLoc();
    Value input = adaptor.getInput();
    Value count = LLVM::ExtractValueOp::create(rewriter, loc, input, 1);
    Value one = LLVM::ConstantOp::create(rewriter, loc, rewriter.getI64Type(),
                                         rewriter.getI64IntegerAttr(1));
    Value sum = LLVM::AddOp::create(rewriter, loc, count, one);
    rewriter.replaceOpWithNewOp<LLVM::InsertValueOp>(op, input, sum, 1);
    return success();
  }
};

struct LowerToLLVMPass : PassWrapper<LowerToLLVMPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(LowerToLLVMPass)
  StringRef getArgument() const final { return "srf4-lower-to-llvm"; }
  StringRef getDescription() const final {
    return "Lower SRF4 functions and value contexts to LLVM";
  }
  void getDependentDialects(DialectRegistry &registry) const final {
    registry.insert<LLVM::LLVMDialect>();
  }
  void runOnOperation() override {
    ModuleOp module = getOperation();
    eraseInstructionMarkers(module);

    // Every pattern uses the same context conversion, including function
    // signatures, calls, returns, and block arguments. Populate only supported
    // dialects; unrelated loaded dialects need no LLVM conversion interfaces.
    LLVMTypeConverter types(&getContext());
    types.addConversion([&](towerRuntime::ContextType) {
      return LLVM::LLVMStructType::getLiteral(
          &getContext(), {LLVM::LLVMPointerType::get(&getContext()),
                          IntegerType::get(&getContext(), 64)});
    });
    RewritePatternSet patterns(&getContext());
    patterns.add<LowerIncrement>(types, &getContext());
    arith::populateArithToLLVMConversionPatterns(types, patterns);
    cf::populateControlFlowToLLVMConversionPatterns(types, patterns);
    populateFuncToLLVMConversionPatterns(types, patterns);
    LLVMConversionTarget target(getContext());
    target.addLegalOp<ModuleOp>();
    if (failed(applyFullConversion(module, target, std::move(patterns))))
      return signalPassFailure();
    SmallVector<UnrealizedConversionCastOp> casts, remaining;
    module.walk([&](UnrealizedConversionCastOp op) { casts.push_back(op); });
    reconcileUnrealizedCasts(casts, &remaining);
    if (!remaining.empty()) {
      remaining.front().emitError("unresolved SRF4 LLVM type conversion");
      return signalPassFailure();
    }
    if (failed(finalizeNativeTransfers(module)))
      signalPassFailure();
  }
};
} // namespace

std::unique_ptr<Pass> mlir::srf4::createLowerToLLVMPass() {
  return std::make_unique<LowerToLLVMPass>();
}

void mlir::srf4::registerLowerToLLVMPass() {
  PassRegistration<LowerToLLVMPass>();
}
