# Adapt the upstream WasmSSA conversion for IR with TowerRuntime markers.
add_mlir_conversion_library(JitCalcRaiseMeteredWasm
  RaiseMeteredWasm.cpp

  DEPENDS
  JitCalcExperimentsConversionPassIncGen
  MLIRTowerRuntimeOpsIncGen

  LINK_LIBS PUBLIC
  MLIRTowerRuntimeDialect
  MLIRWasmRaise
  )
