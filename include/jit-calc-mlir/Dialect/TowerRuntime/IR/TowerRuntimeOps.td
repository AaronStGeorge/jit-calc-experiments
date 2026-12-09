// Define TowerRuntime context, instruction-budget, and closed CPS operations.

#ifndef TOWERRUNTIME_OPS
#define TOWERRUNTIME_OPS

include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeTypes.td"
include "mlir/Interfaces/InferTypeOpInterface.td"
include "mlir/Interfaces/SideEffectInterfaces.td"
include "mlir/IR/SymbolInterfaces.td"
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

// A program scopes logical points independently of the eventual native ABI.
// Point function types describe only inputs; the enclosing program owns the
// eventual result type shared by every implementation and transfer.
def TowerRuntime_ProgramOp
    : TowerRuntime_Op<"program", [SymbolName, SymbolVisibility, Symbol,
                                  SymbolTable, IsolatedFromAbove, SingleBlock,
                                  NoTerminator]> {
  let summary = "A typed CPS program with locally scoped logical points";
  let arguments = (ins SymbolNameAttr:$sym_name,
      TypeAttrOf<FunctionType>:$function_type, FlatSymbolRefAttr:$entry,
      OptionalAttr<StrAttr>:$sym_visibility);
  let regions = (region AnyRegion:$body);
  let assemblyFormat =
      "$sym_name `:` $function_type `entry` `(` $entry `)` (`visibility` "
      "$sym_visibility^)? attr-dict-with-keyword $body";
  let hasVerifier = 1;
  let hasRegionVerifier = 1;
}

def TowerRuntime_PointOp
    : TowerRuntime_Op<"point", [SymbolName, SymbolVisibility, Symbol,
                                HasParent<"ProgramOp">]> {
  let summary = "Declare the ordered input payload of a logical CPS point";
  let arguments = (ins SymbolNameAttr:$sym_name,
      TypeAttrOf<FunctionType>:$function_type,
      OptionalAttr<StrAttr>:$sym_visibility);
  let assemblyFormat =
      "$sym_name `:` $function_type (`visibility` $sym_visibility^)? attr-dict";
  let hasVerifier = 1;
}

def TowerRuntime_BlockOp
    : TowerRuntime_Op<"block", [SymbolName, SymbolVisibility, Symbol,
                                IsolatedFromAbove, SingleBlock,
                                HasParent<"ProgramOp">]> {
  let summary = "An isolated straight-line implementation of a CPS point";
  let arguments = (ins SymbolNameAttr:$sym_name, FlatSymbolRefAttr:$point,
      OptionalAttr<StrAttr>:$sym_visibility);
  let regions = (region AnyRegion:$body);
  let assemblyFormat = "$sym_name `entry` `(` $point `)` (`visibility` "
                       "$sym_visibility^)? attr-dict-with-keyword $body";
  let hasVerifier = 1;
}

def TowerRuntime_YieldOp
    : TowerRuntime_Op<"yield", [Terminator, HasParent<"BlockOp">]> {
  let summary = "Transfer an ordered payload to a logical point";
  let arguments = (ins FlatSymbolRefAttr:$dest, Variadic<AnyType>:$args);
  let assemblyFormat = "$dest `(` ($args^ `:` type($args))? `)` attr-dict";
  let hasVerifier = 1;
}

def TowerRuntime_CondYieldOp
    : TowerRuntime_Op<"cond_yield", [Terminator, AttrSizedOperandSegments,
                                     HasParent<"BlockOp">]> {
  let summary = "Select one of two typed logical transfers";
  let arguments = (ins I1:$condition, FlatSymbolRefAttr:$true_dest,
      Variadic<AnyType>:$true_args, FlatSymbolRefAttr:$false_dest,
      Variadic<AnyType>:$false_args);
  let assemblyFormat = [{
    $condition `,` $true_dest `(` ($true_args^ `:` type($true_args))? `)` `,`
    $false_dest `(` ($false_args^ `:` type($false_args))? `)` attr-dict
  }];
  let hasVerifier = 1;
}

def TowerRuntime_FinishOp
    : TowerRuntime_Op<"finish", [Terminator, HasParent<"BlockOp">]> {
  let summary = "Complete a program with its eventual results";
  let arguments = (ins Variadic<AnyType>:$values);
  let assemblyFormat = "$values attr-dict `:` type($values)";
  let hasVerifier = 1;
}

#endif // TOWERRUNTIME_OPS
