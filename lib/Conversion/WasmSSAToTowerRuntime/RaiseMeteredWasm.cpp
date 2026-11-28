// Convert WasmSSA to func/arith/cf/math/memref operations while preserving the
// instruction-budget markers for the later context-threading pass.

#include "jit-calc-mlir/Conversion/Passes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "mlir/Conversion/RaiseWasm/RaiseWasmMLIR.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/Math/IR/Math.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/BuiltinDialect.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Pass/Pass.h"
#include "llvm/ADT/SmallVector.h"

namespace mlir {
#define GEN_PASS_DEF_RAISEMETEREDWASM
#include "jit-calc-mlir/Conversion/Passes.h.inc"

namespace {
class RaiseMeteredWasm : public impl::RaiseMeteredWasmBase<RaiseMeteredWasm> {
public:
  using Base::Base;

  void runOnOperation() override {
    ModuleOp module = getOperation();
    auto &context = getContext();
    ConversionTarget target(context);
    target.addIllegalDialect<wasmssa::WasmSSADialect,
                             towerRuntime::TowerRuntimeDialect>();
    target.addLegalDialect<BuiltinDialect, arith::ArithDialect,
                           cf::ControlFlowDialect, func::FuncDialect,
                           math::MathDialect, memref::MemRefDialect>();
    // Preserve existing markers even when one Wasm instruction expands into
    // several operations. The comparison still has one charge, for example:
    //
    // Before:
    //   tower_runtime.charge
    //   %flag = wasmssa.lt_si %lhs %rhs : i32 -> i32
    //   tower_runtime.checkpoint
    // After:
    //   tower_runtime.charge
    //   %cmp = arith.cmpi slt, %lhs, %rhs : i32
    //   %flag = arith.extui %cmp : i1 to i32
    //   tower_runtime.checkpoint
    //
    // This pass does not add markers or expand them into context operations.
    // Other TowerRuntime operations, such as check_swap, remain illegal here.
    target.addLegalOp<towerRuntime::ChargeOp, towerRuntime::CheckpointOp>();

    // Local references become rank-zero memrefs so local_get/local_set can
    // load and store them. Function parameters take their local reference's
    // element type; when a parameter is used as a local, materialize a slot
    // holding that value:
    //
    // Before:
    //   wasmssa.func exported @read(%arg: !wasmssa<local ref to i32>) -> i32 {
    //     tower_runtime.checkpoint
    //     %value = wasmssa.local_get %arg : ref to i32
    //     wasmssa.return %value : i32
    //   }
    // After:
    //   func.func @read(%arg: i32) -> i32 {
    //     %slot = memref.alloca() : memref<i32>
    //     memref.store %arg, %slot[] : memref<i32>
    //     tower_runtime.checkpoint
    //     %value = memref.load %slot[] : memref<i32>
    //     return %value : i32
    //   }
    //
    // The argument-slot initialization precedes the existing body markers.
    TypeConverter types;
    types.addConversion([](Type type) { return type; });
    types.addConversion([](wasmssa::LocalRefType type) {
      return MemRefType::get({}, type.getElementType());
    });
    types.addTargetMaterialization([](OpBuilder &builder, MemRefType destType,
                                      ValueRange values,
                                      Location loc) -> Value {
      if (values.size() != 1 ||
          values.front().getType() != destType.getElementType())
        return {};
      auto local = memref::AllocaOp::create(builder, loc, destType);
      memref::StoreOp::create(builder, loc, values.front(), local.getResult());
      return local.getResult();
    });

    // Qualify imported symbols with their Wasm module and field names. Save
    // those names before conversion replaces the import declarations, then
    // rename the converted symbols and their uses. Declaration/call excerpts:
    //
    // Before:
    //   wasmssa.import_func "observe" from "env" as @observe : (i32) -> ()
    //   wasmssa.call @observe(%value) : (i32) -> ()
    // After:
    //   func.func private @"env::observe"(i32)
    //   func.call @"env::observe"(%value) : (i32) -> ()
    SmallVector<std::pair<StringAttr, StringAttr>> imports;
    for (auto import : module.getOps<wasmssa::ImportOpInterface>())
      imports.emplace_back(
          import.getSymbolName(),
          StringAttr::get(&context, import.getQualifiedImportName()));

    RewritePatternSet patterns(&context);
    populateRaiseWasmMLIRConversionPatterns(types, patterns);
    // Fail if any WasmSSA operation or non-marker TowerRuntime operation
    // cannot be converted; this is not a partial lowering.
    if (failed(applyFullConversion(module, target, std::move(patterns))))
      return signalPassFailure();

    // A rename must find the converted symbol and an unoccupied qualified
    // name. SymbolTable::rename also updates references, including calls.
    SymbolTable symbols(module);
    for (auto [oldName, newName] : imports) {
      if (oldName == newName)
        continue;
      if (!symbols.lookup(oldName) || symbols.lookup(newName) ||
          failed(symbols.rename(oldName, newName))) {
        module.emitError() << "could not rename Wasm import " << oldName
                           << " to " << newName;
        return signalPassFailure();
      }
    }
  }
};
} // namespace
} // namespace mlir
