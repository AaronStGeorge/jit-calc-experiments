# Lower TowerRuntime ops and thread context types through func/cf conversions.
add_mlir_conversion_library(TowerRuntimeToLLVM
  TowerRuntimeToLLVM.cpp
  ScalarFunctionsToLLVM.cpp
  NativeCPS.cpp

  ADDITIONAL_HEADER_DIRS
  ${PROJECT_SOURCE_DIR}/include/Conversion/TowerRuntimeToLLVM

  DEPENDS
  JitCalcExperimentsConversionPassIncGen

  LINK_COMPONENTS
  Core

  LINK_LIBS PUBLIC
  MLIRArithToLLVM
  MLIRControlFlowToLLVM
  MLIRFuncToLLVM
  MLIRTransformUtils
  TowerRuntimeTransforms
  MLIRFuncTransforms
  MLIRTowerRuntimeDialect
  MLIRLLVMCommonConversion
  MLIRLLVMDialect
  )
