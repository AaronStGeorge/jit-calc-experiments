# Build the SRF3 Wasm import, metering, and shim driver.

set(LLVM_LINK_COMPONENTS Support)

add_llvm_executable(srf3-driver srf3-driver.cpp)
llvm_update_compile_flags(srf3-driver)

target_link_libraries(srf3-driver PRIVATE
  JitCalcRaiseMeteredWasm
  MLIRFuncDialect
  MLIRIR
  MLIRPass
  MLIRSupport
  MLIRTargetWasmImport
  MLIRWasmSSADialect
  TowerRuntimeTransforms
  )

mlir_check_all_link_libraries(srf3-driver)

add_subdirectory(test)
