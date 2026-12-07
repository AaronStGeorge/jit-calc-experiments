# Build the SRF3 Wasm metering, LLVM export, and native JIT driver.

set(LLVM_LINK_COMPONENTS Core OrcJIT Support TargetParser nativecodegen native)

add_llvm_executable(srf3-driver srf3-driver.cpp)
llvm_update_compile_flags(srf3-driver)
target_compile_definitions(srf3-driver PRIVATE
  SRF3_DEFAULT_WASM="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fib.wasm"
  )

target_link_libraries(srf3-driver PRIVATE
  JitCalcRaiseMeteredWasm
  MLIRArithToLLVM
  MLIRBuiltinToLLVMIRTranslation
  MLIRControlFlowToLLVM
  MLIRConvertToLLVMPass
  MLIRFuncDialect
  MLIRFuncToLLVM
  MLIRIR
  MLIRLLVMDialect
  MLIRLLVMToLLVMIRTranslation
  MLIRMathToLLVM
  MLIRMemRefToLLVM
  MLIRPass
  MLIRReconcileUnrealizedCasts
  MLIRSCFToControlFlow
  MLIRSupport
  MLIRTargetLLVMIRExport
  MLIRTargetWasmImport
  MLIRTransforms
  MLIRUBToLLVM
  MLIRWasmSSADialect
  TowerRuntime
  TowerRuntimeToLLVM
  TowerRuntimeTransforms
  )

mlir_check_all_link_libraries(srf3-driver)

add_subdirectory(test)
