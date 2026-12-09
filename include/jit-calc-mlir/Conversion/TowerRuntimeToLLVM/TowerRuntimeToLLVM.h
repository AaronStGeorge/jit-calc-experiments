// Declare TowerRuntime-to-LLVM conversion passes.
#ifndef JIT_CALC_EXPERIMENTS_CONVERSION_TOWERRUNTIMETOLLVM_TOWERRUNTIMETOLLVM_H
#define JIT_CALC_EXPERIMENTS_CONVERSION_TOWERRUNTIMETOLLVM_TOWERRUNTIMETOLLVM_H

#include <memory>

namespace mlir {

class DialectRegistry;
class LLVMTypeConverter;
class RewritePatternSet;
class Pass;

#define GEN_PASS_DECL_TOWERRUNTIMETOLLVMCONVERSIONPASS
#include "jit-calc-mlir/Conversion/Passes.h.inc"

} // namespace mlir

namespace mlir::srf4 {
std::unique_ptr<Pass> createLowerToLLVMPass();
void registerLowerToLLVMPass();
struct NativeOptions {
  bool metered = false;
  bool mixed = false;
  bool statistics = false;
};
std::unique_ptr<Pass> createLowerNativeCPSPass(NativeOptions options = {});
void registerLowerNativeCPSPass();
} // namespace mlir::srf4

#endif // JIT_CALC_EXPERIMENTS_CONVERSION_TOWERRUNTIMETOLLVM_TOWERRUNTIMETOLLVM_H
