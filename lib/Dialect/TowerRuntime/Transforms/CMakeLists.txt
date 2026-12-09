# Build the MLIR transforms for TowerRuntime player code.
add_mlir_dialect_library(TowerRuntimeTransforms
        VerifyPromotedLocals.cpp
        CreateShimFunction.cpp
        InstrumentWasmBudget.cpp
        ThreadTowerRuntimeContext.cpp

        ADDITIONAL_HEADER_DIRS
        ${PROJECT_SOURCE_DIR}/include/Dialect/TowerRuntime

        DEPENDS
        MLIRTowerRuntimeOpsIncGen
        MLIRTowerRuntimePassesIncGen

        LINK_LIBS PUBLIC
        MLIRControlFlowInterfaces
        MLIRIR
        MLIRInferTypeOpInterface
        MLIRFuncDialect
        MLIRPass
        MLIRTowerRuntimeDialect

        PRIVATE
        MLIRWasmSSADialect
        )
