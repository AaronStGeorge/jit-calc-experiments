// Define TowerRuntime context operations and Wasm instruction-budget markers.

#ifndef TOWERRUNTIME_OPS
#define TOWERRUNTIME_OPS

include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeTypes.td"
include "mlir/Interfaces/InferTypeOpInterface.td"
include "mlir/Interfaces/SideEffectInterfaces.td"
include "mlir/Dialect/LLVMIR/LLVMTypes.td"

def TowerRuntime_DumpContextOp : TowerRuntime_Op<"dump"> {
    let summary = "Dumps a TowerRuntime context to stdout.";
    let description = [{
        Dumps a TowerRuntime context to stdout.
    }];

    let arguments = (ins TowerRuntime_Context:$input);

    let assemblyFormat = [{
        $input attr-dict `:` type($input)
    }];
}

def TowerRuntime_CheckSwapOp : TowerRuntime_Op<"check_swap"> {
    let summary = "Swaps if context op count is reached.";
    let description = [{
        TowerRuntime context stores a tread context and an op limit. CheckSwapOp
        checks if the op count has reached the op limit and if so swaps to the
        stored context. After the swap returns, the count is reset.
    }];

    let arguments = (ins TowerRuntime_Context:$input);
    let results = (outs TowerRuntime_Context);

    let assemblyFormat = [{
        $input attr-dict `:` type($input)
    }];
}

def TowerRuntime_IncrementCountOp : TowerRuntime_Op<"increment_count"> {
    let summary = "Increment TowerRuntime context op count.";
    let description = [{
        Increment TowerRuntime context count.
    }];

    let arguments = (ins TowerRuntime_Context:$input);
    let results = (outs TowerRuntime_Context);

    let assemblyFormat = [{
        $input attr-dict `:` type($input)
    }];
}

// Keep these markers context-free until raising exposes the CFG edges. Neither
// is Pure: removing a marker changes how many instructions run before yielding.
def TowerRuntime_ChargeOp : TowerRuntime_Op<"charge"> {
    let summary = "Charge one instruction to the active budget.";
    let assemblyFormat = "attr-dict";
}

def TowerRuntime_CheckpointOp : TowerRuntime_Op<"checkpoint"> {
    let summary = "Yield if the active instruction budget is exhausted.";
    let assemblyFormat = "attr-dict";
}

def TowerRuntime_LoadOp : TowerRuntime_Op<"load"> {
    let summary = "Load a TowerRuntime context from pointer.";
    let description = [{
        Useful for interfacing with C code.
    }];

    let arguments = (ins LLVMPointerType:$input);
    let results = (outs TowerRuntime_Context);

    let assemblyFormat = [{
        $input attr-dict `:` type($input)
    }];
}


#endif // TOWERRUNTIME_OPS
