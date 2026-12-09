# Build the SRF4 host driver using the main transform and conversion libraries.
set(LLVM_LINK_COMPONENTS Core OrcJIT Support TargetParser nativecodegen native)
# The host lifecycle helper owns one invocation's overflow.
add_library(SRF4Runtime STATIC Runtime.cpp)
target_include_directories(SRF4Runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
add_llvm_executable(srf4-driver PARTIAL_SOURCES_INTENDED srf4-driver.cpp)
llvm_update_compile_flags(srf4-driver)
target_link_libraries(srf4-driver PRIVATE
  TowerRuntimeTransforms TowerRuntimeToLLVM
  MLIRBuiltinToLLVMIRTranslation MLIRLLVMToLLVMIRTranslation
  MLIRTargetLLVMIRExport MLIRTransforms MLIRTransformUtils
  MLIRMemRefTransforms MLIRTargetWasmImport JitCalcRaiseMeteredWasm
  SRF4Runtime
)
target_compile_definitions(srf4-driver PRIVATE
  SRF4_DEFAULT_WASM="${PROJECT_SOURCE_DIR}/experiments/slow-roll-fibonacci-3/fixtures/fib.wasm")
mlir_check_all_link_libraries(srf4-driver)
add_subdirectory(test)
