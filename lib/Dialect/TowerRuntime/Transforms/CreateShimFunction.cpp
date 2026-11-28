// Generate a three-pointer native shim for a player with trailing context.

#include "mlir/Conversion/LLVMCommon/StructBuilder.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/LLVMIR/LLVMTypes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/ImplicitLocOpBuilder.h"
#include "mlir/IR/Location.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Interfaces/FunctionInterfaces.h"
#include "mlir/Support/LogicalResult.h"

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/FormatVariadic.h"

#include <string>

#define DEBUG_TYPE "taco"

namespace mlir {
namespace towerRuntime {
#define GEN_PASS_DEF_SHIMFUNCTION
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h.inc"
} // namespace towerRuntime
} // namespace mlir

using namespace mlir;
using namespace mlir::towerRuntime;

// Game code calls into generated code using a very general, type erased,
// C++ interface that looks like:
//   void entry(TowerRuntimeContext* ctx, void* in, void* out);
// Our job here is to create a shim function between the general type erased
// interface and a generated interface that accepts arguments with a known type.
//
// For example, if the generated entry point has an interface---C++ pseudocode
// here, but the generated code is MLIR---that looks like:
//   struct AddResult {
//     int result;
//     TowerRuntimeContext ctx;
//   };
//   AddResult add(int a, int b, TowerRuntimeContext ctx);
// The context is a value, passed after the guest arguments and returned after
// the guest results. The C++ game code calling into generated code looks like:
//   struct In {
//     int a;
//     int b;
//   };
//   struct Out {
//     int result;
//   };
//   ...
//   In in = {.a = 400, .b = 20};
//   Out out = {.result = -1};
//   start(&ctx, add_shim, &in, &out);
// Here start is the runtime's coroutine launcher; add_shim is the generated
// three-pointer entry point. The shim---again written in C++ pseudocode, but
// actually generated in MLIR---looks like:
//   void add_shim(TowerRuntimeContext *ctx, void *rawIn, void *rawOut)
//   {
//     auto *in = static_cast<In *>(rawIn);
//     auto *out = static_cast<Out *>(rawOut);
//     int a = in->a;
//     int b = in->b;
//     AddResult result = add(a, b, *ctx);
//     out->result = result.result;
//   }
// The invocation has finished, so the shim discards result.ctx rather than
// writing it to the guest output buffer or back through the context pointer.
// It's all a little gnarly, but game code needs to call into co-routine
// functions that are hand written in assembly... So doing something else would
// likely be even more gnarly... Maybe someday it would be worth generating code
// for all types that could pass through so we don't have to do all this
// shim-function-packing-unpacking nonsense.
//
// The pass checks that the final argument and result are context values.
// TODO: there should also be type checking for the guest input/output types
// and their buffer layouts. I'm not sure what the best place to do that is,
// but it should happen somewhere.
class CreateShimFunction
    : public towerRuntime::impl::ShimFunctionBase<CreateShimFunction> {
public:
  using towerRuntime::impl::ShimFunctionBase<
      CreateShimFunction>::ShimFunctionBase;

  void runOnOperation() final {
    if (functionToShim.empty()) {
      return;
    }

    OpBuilder builder(&getContext());
    Location loc = builder.getUnknownLoc();

    // 1. grab function to shim
    auto module = getOperation();
    SymbolTable symbolTable(module);
    Operation *toShimOp = symbolTable.lookup(functionToShim);
    if (!toShimOp) {
      module->emitError(llvm::formatv(
          "module does not contain function named \"{0}\"", functionToShim));
      signalPassFailure();
      return;
    }
    if (!isa<func::FuncOp>(toShimOp)) {
      module->emitError(llvm::formatv(
          "module contains \"{0}\" but it is not a function", functionToShim));
      signalPassFailure();
      return;
    }
    auto funcToShim = cast<func::FuncOp>(toShimOp);
    FunctionType toShimFuncTy = funcToShim.getFunctionType();
    if (toShimFuncTy.getNumInputs() == 0 ||
        !isa<ContextType>(toShimFuncTy.getInputs().back()) ||
        toShimFuncTy.getNumResults() == 0 ||
        !isa<ContextType>(toShimFuncTy.getResults().back())) {
      funcToShim.emitOpError(
          "expected !tower_runtime.ctx as the last argument and result");
      return signalPassFailure();
    }

    // 1.a. apply prefix if requested
    if (!prefix.empty()) {
      funcToShim.setName(
          llvm::formatv("{0}_{1}", prefix, functionToShim).str());
    }

    // 2. create shim function prototype
    builder.setInsertionPointToStart(&module.getBodyRegion().front());

    auto ptrTy = LLVM::LLVMPointerType::get(builder.getContext());
    auto shimFuncTy =
        FunctionType::get(builder.getContext(), {ptrTy, ptrTy, ptrTy}, {});
    std::string shimFunctionName =
        llvm::formatv("{0}_shim", funcToShim.getSymName());
    auto shimFunc =
        func::FuncOp::create(builder, loc, shimFunctionName, shimFuncTy);

    // 3. create shim function body
    builder.setInsertionPointToStart(shimFunc.addEntryBlock());
    auto ctxLoad =
        towerRuntime::LoadOp::create(builder, loc, shimFunc.getArgument(0));

    // 3.a. Read guest inputs in their original order, then append context.
    SmallVector<Value> argsForFuncToShim;
    ArrayRef<Type> nonCtxInputTys = toShimFuncTy.getInputs().drop_back();
    LLVM::LLVMStructType inStructTy =
        LLVM::LLVMStructType::getLiteral(builder.getContext(), nonCtxInputTys);
    for (auto [i, inputTy] : llvm::enumerate(nonCtxInputTys)) {
      auto gepPtr = LLVM::GEPOp::create(builder, loc, ptrTy, inStructTy,
                                        shimFunc.getArgument(1),
                                        ArrayRef<LLVM::GEPArg>{0, i});
      argsForFuncToShim.push_back(
          LLVM::LoadOp::create(builder, loc, inputTy, gepPtr));
    }
    argsForFuncToShim.push_back(ctxLoad);

    // 3.b. Create the call into generated function we're creating a shim for.
    auto call = func::CallOp::create(builder, builder.getUnknownLoc(),
                                     funcToShim, argsForFuncToShim);

    // Discard the final context while preserving every guest result's index.
    // A call returning (i32, !tower_runtime.ctx) writes just the i32 to the
    // output buffer, preserving the native shim's existing ABI.
    auto results = call.getResults().drop_back();

    // 3.c. Write guest results to the type erased pointer to outputs struct.
    SmallVector<Type> resultTypes(results.getTypes());
    LLVM::LLVMStructType outStructTy =
        LLVM::LLVMStructType::getLiteral(builder.getContext(), resultTypes);
    for (auto [i, result] : llvm::enumerate(results)) {
      auto gepPtr = LLVM::GEPOp::create(builder, loc, ptrTy, outStructTy,
                                        shimFunc.getArgument(2),
                                        ArrayRef<LLVM::GEPArg>{0, i});
      LLVM::StoreOp::create(builder, loc, result, gepPtr);
    }

    func::ReturnOp::create(builder, builder.getUnknownLoc());
  };
};
