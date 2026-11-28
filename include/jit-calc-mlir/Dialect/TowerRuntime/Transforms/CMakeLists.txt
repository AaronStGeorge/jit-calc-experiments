# Generate TowerRuntime pass declarations and registration.
set(LLVM_TARGET_DEFINITIONS Passes.td)
mlir_tablegen(Passes.h.inc --gen-pass-decls)
add_public_tablegen_target(MLIRTowerRuntimePassesIncGen)
