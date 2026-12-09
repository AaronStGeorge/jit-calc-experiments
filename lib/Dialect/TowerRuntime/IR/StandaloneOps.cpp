// Verify closed CPS programs, payload mappings, and allocation-free bodies.
//===- StandaloneOps.cpp - Standalone dialect ops ---------------*- C++ -*-===//
//
// This file is licensed under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringSwitch.h"

using namespace mlir;
using namespace mlir::towerRuntime;

namespace {
bool isScalarType(Type type) {
  return type.isSignlessInteger(1) || type.isSignlessInteger(32);
}

bool isContextType(Type type) { return isa<ContextType>(type); }

bool isPayloadType(Type type) {
  return isScalarType(type) || isContextType(type);
}

bool hasContext(ProgramOp program) {
  auto inputs = program.getFunctionType().getInputs();
  return !inputs.empty() && isContextType(inputs.back());
}

LogicalResult verifyContextPayload(Operation *from, TypeRange types,
                                   bool contextful, bool required) {
  unsigned count = llvm::count_if(types, isContextType);
  if (!contextful && count)
    return from->emitOpError(
        "context-free programs cannot carry context payloads");
  if (contextful && ((required && count != 1) || count > 1 ||
                     (count && !isContextType(types.back()))))
    return from->emitOpError(
        "context payload requires one trailing context value");
  return success();
}

// Keep arithmetic in the same trap-free scalar subset as the prepared CFG
// boundary. Memory-effect freedom alone also admits division and remainder,
// whose Wasm traps require an explicit future execution path.
bool isSupportedComputation(Operation &operation) {
  return llvm::StringSwitch<bool>(operation.getName().getStringRef())
      .Cases({"arith.constant", "arith.addi", "arith.subi", "arith.muli"}, true)
      .Cases({"arith.andi", "arith.ori", "arith.xori"}, true)
      .Cases({"arith.cmpi", "arith.select"}, true)
      .Cases({"arith.extsi", "arith.extui", "arith.trunci"}, true)
      .Default(false);
}

LogicalResult verifyInstructionId(Operation *from, Attribute attribute) {
  auto id = dyn_cast_or_null<IntegerAttr>(attribute);
  if (!id || !id.getType().isSignlessInteger(64) || id.getInt() < 0)
    return from->emitOpError("srf4.instruction_id requires a nonnegative i64");
  return success();
}

// Internal helper CFGs cannot loop without reaching another instruction point.
// Check every block, including unreachable text in hand-authored programs.
LogicalResult verifyAcyclicHelpers(BlockOp implementation) {
  llvm::DenseMap<Block *, unsigned> incoming;
  for (Block &block : implementation.getBody())
    incoming[&block] = 0;
  for (Block &block : implementation.getBody())
    for (Block *successor : block.getSuccessors()) {
      if (successor->getParent() != &implementation.getBody())
        return implementation.emitOpError(
            "helper branches must remain inside their implementation");
      ++incoming[successor];
    }
  SmallVector<Block *> ready;
  for (auto [block, count] : incoming)
    if (count == 0)
      ready.push_back(block);
  unsigned visited = 0;
  while (!ready.empty()) {
    Block *block = ready.pop_back_val();
    ++visited;
    for (Block *successor : block->getSuccessors())
      if (--incoming[successor] == 0)
        ready.push_back(successor);
  }
  if (visited != incoming.size())
    return implementation.emitOpError(
        "instruction implementation contains a marker-free helper cycle");
  return success();
}

PointOp lookupPoint(Operation *from, FlatSymbolRefAttr reference) {
  auto program = from->getParentOfType<ProgramOp>();
  if (auto ownProgram = dyn_cast<ProgramOp>(from))
    program = ownProgram;
  if (!program)
    return {};
  return dyn_cast_or_null<PointOp>(
      SymbolTable::lookupSymbolIn(program, reference));
}

LogicalResult verifyPayload(Operation *from, FlatSymbolRefAttr reference,
                            TypeRange types) {
  auto point = lookupPoint(from, reference);
  if (!point)
    return from->emitOpError("unknown point ") << reference;
  // A sibling can still be awaiting its own verifier. Avoid assuming its
  // required attribute is valid while diagnosing malformed textual IR.
  auto typeAttr = point->getAttrOfType<TypeAttr>("function_type");
  auto type =
      typeAttr ? dyn_cast<FunctionType>(typeAttr.getValue()) : FunctionType();
  if (!type)
    return from->emitOpError("point has no valid function type: ") << reference;
  if (!llvm::equal(types, type.getInputs()))
    return from->emitOpError("payload types do not match point ") << reference;
  return success();
}
} // namespace

LogicalResult ProgramOp::verify() {
  if ((*this)->hasAttr("srf4.instruction_granularity") &&
      !(*this)->getAttrOfType<UnitAttr>("srf4.instruction_granularity"))
    return emitOpError("srf4.instruction_granularity must be a unit attribute");
  auto type = getFunctionType();
  auto inputs = type.getInputs();
  auto results = type.getResults();
  unsigned inputContexts = llvm::count_if(inputs, isContextType);
  unsigned resultContexts = llvm::count_if(results, isContextType);
  if (inputContexts || resultContexts) {
    if (inputContexts != 1 || resultContexts != 1 ||
        !isContextType(inputs.back()) || !isContextType(results.back()))
      return emitOpError("context must be a single trailing input and result");
    inputs = inputs.drop_back();
    results = results.drop_back();
  }
  if (results.size() != 1 || !results.front().isSignlessInteger(32) ||
      !llvm::all_of(inputs,
                    [](Type input) { return input.isSignlessInteger(32); }))
    return emitOpError("requires an i32-input, single-i32-result guest "
                       "signature with optional trailing context");
  if (getBody().empty() || getBody().front().getNumArguments() != 0)
    return emitOpError("requires one body block without arguments");
  return success();
}

LogicalResult ProgramOp::verifyRegions() {
  if (failed(
          verifyPayload(*this, getEntryAttr(), getFunctionType().getInputs())))
    return failure();

  llvm::DenseSet<Operation *> implementations;
  for (Operation &operation : getBody().front()) {
    if (isa<PointOp>(operation))
      continue;
    auto block = dyn_cast<BlockOp>(operation);
    if (!block)
      return emitOpError("body may contain only point and block operations");
    auto point = lookupPoint(block, block.getPointAttr());
    if (!point)
      return block.emitOpError("unknown point ") << block.getPointAttr();
    if (!implementations.insert(point).second)
      return block.emitOpError("duplicate implementation of point ")
             << block.getPointAttr();
  }
  llvm::DenseSet<int64_t> instructionIds;
  for (auto point : getBody().front().getOps<PointOp>()) {
    if (!implementations.contains(point))
      return point.emitOpError("has no block implementation");
    if (auto id = point->getAttrOfType<IntegerAttr>("srf4.instruction_id"))
      if (!instructionIds.insert(id.getInt()).second)
        return point.emitOpError("duplicate instruction ID");
  }
  if ((*this)->hasAttr("srf4.instruction_granularity") &&
      instructionIds.empty())
    return emitOpError(
        "instruction program requires at least one source point");
  return success();
}

LogicalResult PointOp::verify() {
  auto type = getFunctionType();
  if (type.getNumResults() != 0)
    return emitOpError(
        "point types declare inputs only; results belong to the program");
  if (!llvm::all_of(type.getInputs(), isPayloadType))
    return emitOpError("payload requires i1/i32 scalar values or context");
  auto program = (*this)->getParentOfType<ProgramOp>();
  if (failed(verifyContextPayload(*this, type.getInputs(), hasContext(program),
                                  /*required=*/true)))
    return failure();
  bool instructions = program->hasAttr("srf4.instruction_granularity");
  Attribute source = (*this)->getAttr("srf4.instruction_id");
  Attribute administrative = (*this)->getAttr("srf4.administrative");
  if (!instructions && (source || administrative))
    return emitOpError(
        "source and administrative points require instruction granularity");
  if (instructions) {
    if (static_cast<bool>(source) == static_cast<bool>(administrative))
      return emitOpError(
          "requires exactly one instruction or administrative identity");
    if (administrative && !isa<UnitAttr>(administrative))
      return emitOpError("srf4.administrative must be a unit attribute");
    if (static_cast<bool>(administrative) !=
        (getSymName() == program.getEntry()))
      return emitOpError("only the program entry may be administrative");
    if (source && failed(verifyInstructionId(*this, source)))
      return failure();
  }
  return success();
}

LogicalResult BlockOp::verify() {
  if (getBody().empty())
    return emitOpError("requires a nonempty implementation body");
  auto program = (*this)->getParentOfType<ProgramOp>();
  bool contextful = hasContext(program);
  bool instructions = program->hasAttr("srf4.instruction_granularity");
  if (!instructions && !llvm::hasSingleElement(getBody()))
    return emitOpError("basic-block implementation requires one body block");
  Block &entry = getBody().front();
  if (failed(verifyPayload(*this, getPointAttr(), entry.getArgumentTypes())))
    return failure();
  auto point = lookupPoint(*this, getPointAttr());
  bool administrative = point->hasAttr("srf4.administrative");
  unsigned markerCount = 0;
  for (Block &body : getBody()) {
    if (!llvm::all_of(body.getArgumentTypes(), isPayloadType))
      return emitOpError("helper arguments require supported payload types");
    // Internal exit blocks may capture the current context without arguments.
    // Any explicit context argument still occupies the final payload position.
    if (failed(verifyContextPayload(*this, body.getArgumentTypes(), contextful,
                                    /*required=*/false)))
      return failure();
    if (body.empty() ||
        (!isa<YieldOp, CondYieldOp, FinishOp>(body.back()) &&
         !(instructions && isa<cf::BranchOp, cf::CondBranchOp>(body.back()))))
      return emitOpError(
          "requires yield, cond_yield, or finish as its terminator");
    if (administrative && isa<FinishOp>(body.back()))
      return emitOpError(
          "administrative entry must transfer to an instruction point");
    for (Operation &operation : body.without_terminator()) {
      if (auto marker = dyn_cast<ChargeOp>(operation)) {
        auto identity = marker->getAttr("srf4.instruction_id");
        if (identity && failed(verifyInstructionId(marker, identity)))
          return failure();
        ++markerCount;
        if (instructions && (&body != &entry || &operation != &entry.front() ||
                             administrative ||
                             identity != point->getAttr("srf4.instruction_id")))
          return marker.emitOpError(
              "must be the sole entry marker matching its instruction point");
        continue;
      }
      if (isa<IncrementCountOp>(operation)) {
        if (!contextful)
          return operation.emitOpError(
              "context update requires a context-bearing program");
        continue;
      }
      if (!isSupportedComputation(operation) ||
          operation.getNumRegions() != 0 || operation.getNumSuccessors() != 0 ||
          !isMemoryEffectFree(&operation))
        return operation.emitOpError("CPS bodies require supported regionless, "
                                     "trap-free scalar computations");
      if (!llvm::all_of(operation.getOperandTypes(), isScalarType) ||
          !llvm::all_of(operation.getResultTypes(), isScalarType))
        return operation.emitOpError(
            "CPS arithmetic requires scalar operands and results");
    }
  }
  if (instructions) {
    if (markerCount != (administrative ? 0u : 1u))
      return emitOpError("instruction body requires one entry marker; "
                         "administrative entry requires none");
    return verifyAcyclicHelpers(*this);
  }
  return success();
}

LogicalResult YieldOp::verify() {
  if (failed(verifyPayload(*this, getDestAttr(), getArgs().getTypes())))
    return failure();
  if (lookupPoint(*this, getDestAttr())->hasAttr("srf4.administrative"))
    return emitOpError("cannot transfer to the administrative entry");
  return success();
}

LogicalResult CondYieldOp::verify() {
  if (failed(verifyPayload(*this, getTrueDestAttr(), getTrueArgs().getTypes())))
    return failure();
  if (failed(
          verifyPayload(*this, getFalseDestAttr(), getFalseArgs().getTypes())))
    return failure();
  if (lookupPoint(*this, getTrueDestAttr())->hasAttr("srf4.administrative") ||
      lookupPoint(*this, getFalseDestAttr())->hasAttr("srf4.administrative"))
    return emitOpError("cannot transfer to the administrative entry");
  return success();
}

LogicalResult FinishOp::verify() {
  auto program = (*this)->getParentOfType<ProgramOp>();
  if (!program)
    return emitOpError("requires an enclosing program");
  if (!llvm::equal(getValues().getTypes(),
                   program.getFunctionType().getResults()))
    return emitOpError("finish types do not match the program results");
  return success();
}

#define GET_OP_CLASSES
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.cpp.inc"
