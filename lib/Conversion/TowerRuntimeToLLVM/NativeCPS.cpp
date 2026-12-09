// Normalize typed CPS to one native tail-call ABI and immutable program tables.
#include "jit-calc-mlir/Conversion/TowerRuntimeToLLVM/TowerRuntimeToLLVM.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeOps.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeTypes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "jit-calc-mlir/Runtime/Continuation.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/IR/IRMapping.h"
#include "mlir/IR/SymbolTable.h"
#include "llvm/ADT/StringMap.h"
#include <algorithm>

using namespace mlir;

namespace {
uint32_t unsignedValue(IntegerAttr attribute) {
  return attribute.getValue().getZExtValue();
}

struct NativePoint {
  towerRuntime::PointOp point;
  func::FuncOp function;
  uint32_t id, words, flags;
  uint64_t instructionId;
  func::FuncOp highFunction;
  ArrayAttr highChain;
};

// Layout verification has already established every index and role. Logical
// bodies stay typed until the shared LLVM conversion handles their helper CFG.
class NativeProgram {
public:
  NativeProgram(towerRuntime::ProgramOp program, SymbolTable &symbols,
                srf4::NativeOptions options)
      : program(program), symbols(symbols), builder(program.getContext()),
        loc(program.getLoc()),
        ptr(LLVM::LLVMPointerType::get(program.getContext())),
        i32(builder.getI32Type()), i64(builder.getI64Type()),
        context(towerRuntime::ContextType::get(program.getContext())),
        contextStruct(
            LLVM::LLVMStructType::getLiteral(program.getContext(), {ptr, i64})),
        pointStruct(LLVM::LLVMStructType::getLiteral(
            program.getContext(), {ptr, i32, i32, i64, ptr, i32})),
        stepType(
            builder.getFunctionType({ptr, i32, ptr, i32, i32, context}, {})),
        options(options) {}

  void lower() {
    for (auto point :
         program.getBody().front().getOps<towerRuntime::PointOp>()) {
      uint32_t words = 0;
      for (Attribute attr : layout(point))
        if (auto word = cast<DictionaryAttr>(attr).getAs<IntegerAttr>("word"))
          words = std::max(words, unsignedValue(word) + 1);
      uint32_t flags = point->hasAttr("srf4.administrative")
                           ? srf4_runtime::Administrative
                           : 0;
      uint64_t instructionId = 0;
      if (auto instruction =
              point->getAttrOfType<IntegerAttr>("srf4.instruction_id")) {
        flags |= srf4_runtime::Instruction;
        instructionId = instruction.getValue().getZExtValue();
      }
      auto function =
          makeFunction("__step_" + point.getSymName(), stepType, true);
      auto chain = options.mixed
                       ? point->getAttrOfType<ArrayAttr>("srf4.high_chain")
                       : ArrayAttr{};
      func::FuncOp high;
      if (chain)
        high = makeFunction("__high_" + point.getSymName(), stepType, true);
      pointIndices[point.getSymName()] = points.size();
      points.push_back(
          {point, function,
           unsignedValue(point->getAttrOfType<IntegerAttr>("srf4.point_id")),
           words, flags, instructionId, high, chain});
    }
    dispatcher = makeFunction("__dispatch", stepType, true);
    start =
        makeFunction("__start", builder.getFunctionType({ptr, ptr}, {}), false);
    resume =
        makeFunction("__resume", builder.getFunctionType({ptr}, {}), false);
    descriptor = makeGlobal(
        "__native_descriptor",
        LLVM::LLVMStructType::getLiteral(
            program.getContext(), {ptr, ptr, ptr, i32, i32, i32, i32, i32}),
        true);
    makePointTable();
    llvm::StringMap<towerRuntime::BlockOp> bodies;
    for (auto block :
         program.getBody().front().getOps<towerRuntime::BlockOp>()) {
      bodies[block.getPoint()] = block;
      auto &point = lookup(block.getPoint());
      lowerBodies(point, point.function, {block});
    }
    for (auto &point : points) {
      if (!point.highFunction)
        continue;
      SmallVector<towerRuntime::BlockOp> chain;
      for (Attribute member : point.highChain)
        chain.push_back(
            bodies.lookup(cast<FlatSymbolRefAttr>(member).getValue()));
      lowerBodies(point, point.highFunction, chain);
    }
    makeDispatcher();
    makeStart();
    makeResume();
    makeDescriptor();
    symbols.erase(program);
  }

private:
  ArrayAttr layout(towerRuntime::PointOp point) {
    return point->getAttrOfType<ArrayAttr>("srf4.layout");
  }
  NativePoint &lookup(StringRef name) {
    return points[pointIndices.lookup(name)];
  }
  Value constant(uint64_t value, Type type) {
    return LLVM::ConstantOp::create(builder, loc, type,
                                    builder.getIntegerAttr(type, value));
  }
  Value castValue(Value value, Type type) {
    if (value.getType() == type)
      return value;
    return UnrealizedConversionCastOp::create(builder, loc, TypeRange{type},
                                              ValueRange{value})
        .getResult(0);
  }
  Value elementAddress(Value base, Type element, Value index) {
    return LLVM::GEPOp::create(builder, loc, ptr, element, base,
                               ValueRange{index});
  }
  Value fieldAddress(Value base, uint64_t offset) {
    return elementAddress(base, builder.getI8Type(), constant(offset, i64));
  }
  void storeField(Value base, uint64_t offset, Value value) {
    LLVM::StoreOp::create(builder, loc, value, fieldAddress(base, offset));
  }
  Value loadField(Value base, uint64_t offset, Type type) {
    return LLVM::LoadOp::create(builder, loc, type, fieldAddress(base, offset));
  }
  void setStatus(Value invocation, srf4_runtime::Status status) {
    storeField(invocation, offsetof(srf4_runtime::Invocation, status),
               constant(static_cast<uint32_t>(status), i32));
  }
  void guard(Value condition) {
    Region *region = builder.getInsertionBlock()->getParent();
    auto *next = new Block(), *trap = new Block();
    region->push_back(next);
    region->push_back(trap);
    cf::CondBranchOp::create(builder, loc, condition, next, ValueRange{}, trap,
                             ValueRange{});
    builder.setInsertionPointToEnd(trap);
    LLVM::Trap::create(builder, loc);
    LLVM::UnreachableOp::create(builder, loc);
    builder.setInsertionPointToEnd(next);
  }
  void guardNoDiagnosticStop(Value invocation) {
    if (!options.metered)
      return;
    Value stop = loadField(
        invocation, offsetof(srf4_runtime::Invocation, stopAtDispatch), i32);
    guard(arith::CmpIOp::create(builder, loc, arith::CmpIPredicate::eq, stop,
                                constant(0, i32)));
  }
  Value lookupRunnablePoint(Value point) {
    guard(arith::CmpIOp::create(builder, loc, arith::CmpIPredicate::ult, point,
                                constant(points.size(), i32)));
    Value tablePointer = LLVM::AddressOfOp::create(builder, loc, table);
    Value index = arith::ExtUIOp::create(builder, loc, i64, point);
    Value entry = elementAddress(tablePointer, pointStruct, index);
    Value flags =
        loadField(entry, offsetof(srf4_runtime::PointDescriptor, flags), i32);
    Value administrative = arith::AndIOp::create(
        builder, loc, flags, constant(srf4_runtime::Administrative, i32));
    guard(arith::CmpIOp::create(builder, loc, arith::CmpIPredicate::eq,
                                administrative, constant(0, i32)));
    return entry;
  }
  func::FuncOp makeFunction(const Twine &suffix, FunctionType type, bool step) {
    auto function =
        func::FuncOp::create(loc, (program.getSymName() + suffix).str(), type);
    function.setPrivate();
    if (step)
      function->setAttr("srf4.native_step", builder.getUnitAttr());
    symbols.insert(function, Block::iterator(program));
    return function;
  }
  LLVM::GlobalOp makeGlobal(const Twine &suffix, Type type, bool exported) {
    builder.setInsertionPoint(program);
    auto global = LLVM::GlobalOp::create(
        builder, loc, type, true,
        exported ? LLVM::Linkage::External : LLVM::Linkage::Internal,
        (program.getSymName() + suffix).str(), Attribute{}, 8);
    symbols.insert(global);
    global.getInitializerRegion().push_back(new Block());
    builder.setInsertionPointToStart(global.getInitializerBlock());
    return global;
  }
  Value functionPointer(func::FuncOp function) {
    Value reference = func::ConstantOp::create(
        builder, loc, function.getFunctionType(), function.getSymName());
    return castValue(reference, ptr);
  }
  Value insert(Value aggregate, Value value, int64_t index) {
    return LLVM::InsertValueOp::create(builder, loc, aggregate, value, index);
  }
  void makePointTable() {
    table =
        makeGlobal("__points",
                   LLVM::LLVMArrayType::get(pointStruct, points.size()), false);
    Value array = LLVM::PoisonOp::create(builder, loc, table.getType());
    for (const NativePoint &point : points) {
      Value descriptor = LLVM::PoisonOp::create(builder, loc, pointStruct);
      descriptor = insert(descriptor, functionPointer(point.function), 0);
      descriptor = insert(descriptor, constant(point.words, i32), 1);
      descriptor = insert(descriptor, constant(point.flags, i32), 2);
      descriptor = insert(descriptor, constant(point.instructionId, i64), 3);
      Value high = point.highFunction ? functionPointer(point.highFunction)
                                      : LLVM::ZeroOp::create(builder, loc, ptr);
      descriptor = insert(descriptor, high, 4);
      descriptor = insert(
          descriptor,
          constant(point.highChain ? point.highChain.size() : 0, i32), 5);
      array = insert(array, descriptor, point.id);
    }
    LLVM::ReturnOp::create(builder, loc, array);
  }
  SmallVector<Value> unpack(NativePoint &point, func::FuncOp function) {
    auto args = function.getArguments();
    SmallVector<Value> words;
    // All overflow reads happen here, before any body or exit can overwrite
    // the reusable buffer. Outgoing permutations are therefore parallel copies:
    // old [a,b] -> new [b,a] loads both a and b before either destination
    // store.
    for (unsigned word = 0; word < point.words; ++word)
      words.push_back(word < 2 ? args[3 + word]
                               : Value(LLVM::LoadOp::create(
                                     builder, loc, i32,
                                     elementAddress(args[2], i32,
                                                    constant(word - 2, i64)))));
    SmallVector<Value> values;
    for (auto [type, attr] : llvm::zip(
             point.point.getFunctionType().getInputs(), layout(point.point))) {
      auto role = cast<DictionaryAttr>(attr);
      if (auto word = role.getAs<IntegerAttr>("word")) {
        Value value = words[unsignedValue(word)];
        values.push_back(type == i32 ? value
                                     : Value(arith::TruncIOp::create(
                                           builder, loc, type, value)));
      } else {
        values.push_back(args[5]);
      }
    }
    return values;
  }
  SmallVector<Value> pack(NativePoint &destination, ValueRange values) {
    SmallVector<Value> words(destination.words);
    for (auto [value, attr] : llvm::zip(values, layout(destination.point))) {
      auto role = cast<DictionaryAttr>(attr);
      auto word = role.getAs<IntegerAttr>("word");
      if (!word)
        continue;
      words[unsignedValue(word)] =
          value.getType() == i32
              ? value
              : Value(arith::ExtUIOp::create(builder, loc, i32, value));
    }
    return words;
  }
  SmallVector<Value> transferArguments(NativePoint &destination,
                                       ArrayRef<Value> words, Value ctx,
                                       Value invocation, Value overflow) {
    for (unsigned word = 2; word < words.size(); ++word)
      LLVM::StoreOp::create(
          builder, loc, words[word],
          elementAddress(overflow, i32, constant(word - 2, i64)));
    Value zero = constant(0, i32);
    return {invocation,
            constant(destination.id, i32),
            overflow,
            words.empty() ? zero : words[0],
            words.size() < 2 ? zero : words[1],
            ctx};
  }
  void yield(StringRef destinationName, ValueRange values,
             func::FuncOp function) {
    // A typed transfer selects the destination's layout, then returns through
    // the uniform dispatcher. For a two-word destination with numeric ID 1:
    //
    // Before:
    //   tower_runtime.yield @next(%y, %x, %ctx
    //       : i32, i32, !tower_runtime.ctx)
    // After (the surrounding native arguments are already available):
    //   %id = llvm.mlir.constant(1 : i32) : i32
    //   func.call @dispatch(%inv, %id, %overflow, %y, %x, %ctx)
    //       {srf4.musttail} : (!llvm.ptr, i32, !llvm.ptr, i32, i32,
    //                         !tower_runtime.ctx) -> ()
    //   return
    //
    // The inline swap uses SSA operands directly. Wider payloads have already
    // been packed before this call, with all incoming overflow read at entry.
    auto &destination = lookup(destinationName);
    auto arguments =
        transferArguments(destination, pack(destination, values), values.back(),
                          function.getArgument(0), function.getArgument(2));
    auto call = func::CallOp::create(builder, loc, dispatcher, arguments);
    call->setAttr("srf4.musttail", builder.getUnitAttr());
    func::ReturnOp::create(builder, loc);
  }
  void finish(ValueRange values, func::FuncOp function) {
    Value invocation = function.getArgument(0);
    storeField(invocation, offsetof(srf4_runtime::Invocation, context),
               castValue(values.back(), contextStruct));
    storeField(invocation, offsetof(srf4_runtime::Invocation, result),
               values.front());
    setStatus(invocation, srf4_runtime::Status::Finished);
    func::ReturnOp::create(builder, loc);
  }
  void lowerBodies(NativePoint &point, func::FuncOp function,
                   ArrayRef<towerRuntime::BlockOp> bodies) {
    Block *entry = function.addEntryBlock();
    builder.setInsertionPointToEnd(entry);
    auto values = unpack(point, function);
    struct BodyCopy {
      Block *entry;
      SmallVector<Operation *> exits;
    };
    SmallVector<BodyCopy> copies;
    for (auto body : bodies) {
      IRMapping mapping;
      body.getBody().cloneInto(&function.getBody(), mapping);
      BodyCopy copy{mapping.lookup(&body.getBody().front()), {}};
      for (Block &block : body.getBody()) {
        Operation *exit = block.getTerminator();
        if (isa<towerRuntime::YieldOp, towerRuntime::CondYieldOp,
                towerRuntime::FinishOp>(exit))
          copy.exits.push_back(mapping.lookup(exit));
      }
      copies.push_back(std::move(copy));
    }
    builder.setInsertionPointToEnd(entry);
    cf::BranchOp::create(builder, loc, copies.front().entry, values);
    for (auto [index, copy] : llvm::enumerate(copies)) {
      for (Operation *exit : copy.exits) {
        builder.setInsertionPoint(exit);
        if (auto transfer = dyn_cast<towerRuntime::YieldOp>(exit)) {
          // In a verified chain [@a, @b], only the designated forward edge
          //   tower_runtime.yield @b(%x, %ctx : i32, !tower_runtime.ctx)
          // becomes
          //   cf.br ^b(%x, %ctx : i32, !tower_runtime.ctx)
          // A final backedge to @a still packs and calls the dispatcher.
          auto next = index + 1 < bodies.size() ? bodies[index + 1]
                                                : towerRuntime::BlockOp{};
          if (next && transfer.getDest() == next.getPoint())
            cf::BranchOp::create(builder, loc, copies[index + 1].entry,
                                 transfer.getArgs());
          else
            yield(transfer.getDest(), transfer.getArgs(), function);
        } else if (auto branch = dyn_cast<towerRuntime::CondYieldOp>(exit)) {
          auto *trueExit = new Block(), *falseExit = new Block();
          function.getBody().push_back(trueExit);
          function.getBody().push_back(falseExit);
          cf::CondBranchOp::create(builder, loc, branch.getCondition(),
                                   trueExit, ValueRange{}, falseExit,
                                   ValueRange{});
          builder.setInsertionPointToEnd(trueExit);
          yield(branch.getTrueDest(), branch.getTrueArgs(), function);
          builder.setInsertionPointToEnd(falseExit);
          yield(branch.getFalseDest(), branch.getFalseArgs(), function);
        } else {
          finish(cast<towerRuntime::FinishOp>(exit).getValues(), function);
        }
        exit->erase();
      }
    }
  }
  void callPoint(Value callee, Value fuel, Value cost, ValueRange args,
                 bool high = false) {
    if (options.metered) {
      Value remaining = arith::SubIOp::create(builder, loc, fuel, cost);
      storeField(args[0], offsetof(srf4_runtime::Invocation, fuel), remaining);
    }
    if (high && options.statistics) {
      Value count = loadField(
          args[0], offsetof(srf4_runtime::Invocation, highEntries), i64);
      count = arith::AddIOp::create(builder, loc, count, constant(1, i64));
      storeField(args[0], offsetof(srf4_runtime::Invocation, highEntries),
                 count);
    }
    auto call = func::CallIndirectOp::create(builder, loc,
                                             castValue(callee, stepType), args);
    call->setAttr("srf4.musttail", builder.getUnitAttr());
    func::ReturnOp::create(builder, loc);
  }
  void makeDispatcher() {
    Block *entry = dispatcher.addEntryBlock();
    builder.setInsertionPointToEnd(entry);
    auto args = entry->getArguments();
    Value target = lookupRunnablePoint(args[1]);
    auto *saveBlock = new Block(), *callBlock = new Block();
    dispatcher.getBody().push_back(saveBlock);
    dispatcher.getBody().push_back(callBlock);
    Value fuel, shouldStop;
    if (options.metered) {
      fuel = loadField(args[0], offsetof(srf4_runtime::Invocation, fuel), i64);
      shouldStop = arith::CmpIOp::create(builder, loc, arith::CmpIPredicate::eq,
                                         fuel, constant(0, i64));
    } else {
      Value stop = loadField(
          args[0], offsetof(srf4_runtime::Invocation, stopAtDispatch), i32);
      shouldStop = arith::CmpIOp::create(builder, loc, arith::CmpIPredicate::ne,
                                         stop, constant(0, i32));
    }
    cf::CondBranchOp::create(builder, loc, shouldStop, saveBlock, ValueRange{},
                             callBlock, ValueRange{});
    builder.setInsertionPointToEnd(saveBlock);
    // The outgoing overflow is already packed. Save the pending arguments
    // before entering their block, then publish Suspended only after the
    // complete header is visible to the returning host call.
    // Before: tower_runtime.yield @next(%x, %y, %ctx
    //             : i32, i32, !tower_runtime.ctx)
    // After, on the stop path (field addresses and context pair computed):
    //   llvm.store %nextID, %pointSlot : i32, !llvm.ptr
    //   llvm.store %x, %inline0Slot : i32, !llvm.ptr
    //   llvm.store %y, %inline1Slot : i32, !llvm.ptr
    //   llvm.store %pair, %contextSlot : !llvm.struct<(ptr, i64)>, !llvm.ptr
    //   %suspended = llvm.mlir.constant(2 : i32) : i32
    //   llvm.store %suspended, %statusSlot : i32, !llvm.ptr
    //   return
    // Diagnostic Resume calls @next directly once. Metered Resume rechecks
    // fuel through dispatch, so a zero budget preserves the pending point.
    storeField(args[0], offsetof(srf4_runtime::Invocation, point), args[1]);
    storeField(args[0], offsetof(srf4_runtime::Invocation, inline0), args[3]);
    storeField(args[0], offsetof(srf4_runtime::Invocation, inline1), args[4]);
    storeField(args[0], offsetof(srf4_runtime::Invocation, context),
               castValue(args[5], contextStruct));
    setStatus(args[0], srf4_runtime::Status::Suspended);
    func::ReturnOp::create(builder, loc);
    builder.setInsertionPointToEnd(callBlock);
    if (options.mixed) {
      Value high = loadField(
          target, offsetof(srf4_runtime::PointDescriptor, highBlock), ptr);
      Value cost = loadField(
          target, offsetof(srf4_runtime::PointDescriptor, highCost), i32);
      cost = arith::ExtUIOp::create(builder, loc, i64, cost);
      Value present =
          LLVM::ICmpOp::create(builder, loc, LLVM::ICmpPredicate::ne, high,
                               LLVM::ZeroOp::create(builder, loc, ptr));
      Value affordable = arith::CmpIOp::create(
          builder, loc, arith::CmpIPredicate::uge, fuel, cost);
      Value useHigh = arith::AndIOp::create(builder, loc, present, affordable);
      auto *highBlock = new Block(), *lowBlock = new Block();
      dispatcher.getBody().push_back(highBlock);
      dispatcher.getBody().push_back(lowBlock);
      cf::CondBranchOp::create(builder, loc, useHigh, highBlock, ValueRange{},
                               lowBlock, ValueRange{});
      builder.setInsertionPointToEnd(highBlock);
      callPoint(high, fuel, cost, args, /*high=*/true);
      builder.setInsertionPointToEnd(lowBlock);
    }
    // Zero fuel took the save edge without executing the source marker.
    // The admitted low instruction debits one before its trace or guest work:
    //   %one = llvm.mlir.constant(1 : i64) : i64
    //   %remaining = arith.subi %fuel, %one : i64
    //   llvm.store %remaining, %fuelSlot : i64, !llvm.ptr
    // High entry instead debits its verified chain length. Both paths can
    // finish at zero without another checkpoint.
    Value callee = LLVM::LoadOp::create(builder, loc, ptr, target);
    callPoint(callee, fuel, options.metered ? constant(1, i64) : Value{}, args);
  }
  void makeStart() {
    auto &entry = lookup(program.getEntry());
    Block *block = start.addEntryBlock();
    builder.setInsertionPointToEnd(block);
    Value invocation = block->getArgument(0), arguments = block->getArgument(1);
    Value status =
        loadField(invocation, offsetof(srf4_runtime::Invocation, status), i32);
    guard(arith::CmpIOp::create(
        builder, loc, arith::CmpIPredicate::eq, status,
        constant(static_cast<uint32_t>(srf4_runtime::Status::Ready), i32)));
    guardNoDiagnosticStop(invocation);
    storeField(invocation, offsetof(srf4_runtime::Invocation, program),
               LLVM::AddressOfOp::create(builder, loc, descriptor));
    setStatus(invocation, srf4_runtime::Status::Running);
    Value pair = LLVM::LoadOp::create(builder, loc, contextStruct, invocation);
    Value ctx = castValue(pair, context);
    Value overflow = LLVM::LoadOp::create(
        builder, loc, ptr,
        fieldAddress(invocation, offsetof(srf4_runtime::Invocation, overflow)));
    // Verified entry scalars are i32 guest arguments; context takes no
    // words. Read all arguments before overflow stores, even if they alias.
    guestArguments = entry.words;
    SmallVector<Value> words;
    for (unsigned word = 0; word < guestArguments; ++word)
      words.push_back(LLVM::LoadOp::create(
          builder, loc, i32,
          elementAddress(arguments, i32, constant(word, i64))));
    auto incoming = transferArguments(entry, words, ctx, invocation, overflow);
    // The host wrapper retains one frame. Administrative initialization runs
    // once through a direct entry call and is never a dispatcher destination.
    func::CallOp::create(builder, loc,
                         entry.flags & srf4_runtime::Administrative
                             ? entry.function
                             : dispatcher,
                         incoming);
    func::ReturnOp::create(builder, loc);
  }
  void makeResume() {
    Block *entry = resume.addEntryBlock();
    builder.setInsertionPointToEnd(entry);
    Value invocation = entry->getArgument(0);
    Value status =
        loadField(invocation, offsetof(srf4_runtime::Invocation, status), i32);
    Value suspended = arith::CmpIOp::create(
        builder, loc, arith::CmpIPredicate::eq, status,
        constant(static_cast<uint32_t>(srf4_runtime::Status::Suspended), i32));
    Value owner =
        loadField(invocation, offsetof(srf4_runtime::Invocation, program), ptr);
    Value matches = LLVM::ICmpOp::create(
        builder, loc, LLVM::ICmpPredicate::eq, owner,
        LLVM::AddressOfOp::create(builder, loc, descriptor));
    guard(arith::AndIOp::create(builder, loc, suspended, matches));
    guardNoDiagnosticStop(invocation);
    Value point =
        loadField(invocation, offsetof(srf4_runtime::Invocation, point), i32);
    Value target = lookupRunnablePoint(point);
    Value overflow = loadField(
        invocation, offsetof(srf4_runtime::Invocation, overflow), ptr);
    Value first =
        loadField(invocation, offsetof(srf4_runtime::Invocation, inline0), i32);
    Value second =
        loadField(invocation, offsetof(srf4_runtime::Invocation, inline1), i32);
    Value pair = LLVM::LoadOp::create(builder, loc, contextStruct, invocation);
    setStatus(invocation, srf4_runtime::Status::Running);
    SmallVector<Value> incoming{invocation, point,  overflow,
                                first,      second, castValue(pair, context)};
    if (options.metered) {
      // A replenished budget is checked before the pending instruction.
      func::CallOp::create(builder, loc, dispatcher, incoming);
    } else {
      // Diagnostic Resume enters the saved block once. Its next transfer
      // reaches dispatch; leaving stopAtDispatch set runs one logical block.
      Value callee = LLVM::LoadOp::create(builder, loc, ptr, target);
      func::CallIndirectOp::create(builder, loc, castValue(callee, stepType),
                                   incoming);
    }
    func::ReturnOp::create(builder, loc);
  }
  void makeDescriptor() {
    builder.setInsertionPointToStart(descriptor.getInitializerBlock());
    Value value = LLVM::PoisonOp::create(builder, loc, descriptor.getType());
    value = insert(value, functionPointer(start), 0);
    value = insert(value, functionPointer(resume), 1);
    value = insert(value, LLVM::AddressOfOp::create(builder, loc, table), 2);
    value = insert(value, constant(points.size(), i32), 3);
    value = insert(value,
                   constant(unsignedValue(program->getAttrOfType<IntegerAttr>(
                                "srf4.overflow_words")),
                            i32),
                   4);
    value = insert(value, constant(guestArguments, i32), 5);
    value = insert(value, constant(lookup(program.getEntry()).id, i32), 6);
    uint32_t flags = (options.metered ? srf4_runtime::Metered : 0) |
                     (options.mixed ? srf4_runtime::Mixed : 0);
    value = insert(value, constant(flags, i32), 7);
    LLVM::ReturnOp::create(builder, loc, value);
    program->getParentOfType<ModuleOp>()->setAttr(
        "srf4.native_descriptor",
        FlatSymbolRefAttr::get(descriptor.getSymNameAttr()));
  }

  towerRuntime::ProgramOp program;
  SymbolTable &symbols;
  OpBuilder builder;
  Location loc;
  Type ptr, i32, i64, context;
  LLVM::LLVMStructType contextStruct, pointStruct;
  FunctionType stepType;
  srf4::NativeOptions options;
  SmallVector<NativePoint> points;
  llvm::StringMap<size_t> pointIndices;
  func::FuncOp dispatcher, start, resume;
  LLVM::GlobalOp table, descriptor;
  uint32_t guestArguments = 0;
};

struct LowerNativeCPSPass
    : PassWrapper<LowerNativeCPSPass, OperationPass<ModuleOp>> {
  MLIR_DEFINE_EXPLICIT_INTERNAL_INLINE_TYPE_ID(LowerNativeCPSPass)
  LowerNativeCPSPass() = default;
  LowerNativeCPSPass(const LowerNativeCPSPass &other) : PassWrapper(other) {}
  explicit LowerNativeCPSPass(srf4::NativeOptions options) {
    metered = options.metered;
    mixed = options.mixed;
    statistics = options.statistics;
  }
  Option<bool> metered{
      *this, "metered",
      llvm::cl::desc("Debit one fuel unit per source instruction"),
      llvm::cl::init(false)};
  Option<bool> mixed{*this, "mixed",
                     llvm::cl::desc("Select affordable planned high blocks"),
                     llvm::cl::init(false)};
  Option<bool> statistics{*this, "statistics",
                          llvm::cl::desc("Count admitted high-block entries"),
                          llvm::cl::init(false)};
  StringRef getArgument() const final { return "srf4-lower-native-cps"; }
  StringRef getDescription() const final {
    return "Normalize CPS to a uniform native tail-call ABI";
  }
  void getDependentDialects(DialectRegistry &registry) const final {
    registry
        .insert<arith::ArithDialect, cf::ControlFlowDialect, func::FuncDialect,
                LLVM::LLVMDialect, towerRuntime::TowerRuntimeDialect>();
  }
  void runOnOperation() override {
    ModuleOp module = getOperation();
    if ((mixed || statistics) && !metered) {
      module.emitError("mixed dispatch and statistics require metered mode");
      return signalPassFailure();
    }
    if (failed(srf4::verifyContinuationLayouts(module)))
      return signalPassFailure();
    if (mixed && failed(srf4::verifyHighBlocks(module)))
      return signalPassFailure();
    SmallVector<towerRuntime::ProgramOp> programs(
        module.getOps<towerRuntime::ProgramOp>());
    if (programs.size() != 1) {
      module.emitError("native lowering requires exactly one CPS program");
      return signalPassFailure();
    }
    auto program = programs.front();
    if (metered && !program->hasAttr("srf4.instruction_granularity")) {
      program.emitError(
          "metered native lowering requires instruction granularity");
      return signalPassFailure();
    }
    SymbolTable symbols(module);
    NativeProgram(program, symbols, {metered, mixed, statistics}).lower();
  }
};
} // namespace

std::unique_ptr<Pass>
mlir::srf4::createLowerNativeCPSPass(NativeOptions options) {
  return std::make_unique<LowerNativeCPSPass>(options);
}
void mlir::srf4::registerLowerNativeCPSPass() {
  PassRegistration<LowerNativeCPSPass>();
}
