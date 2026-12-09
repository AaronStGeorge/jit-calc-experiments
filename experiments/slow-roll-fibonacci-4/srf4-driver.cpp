// Inspect and execute the Fibonacci CPS pipeline and its cooperative game.

#include "Execution.h"
#include "jit-calc-mlir/Conversion/Passes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "jit-calc-mlir/Runtime/Continuation.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/ControlFlow/IR/ControlFlowOps.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/MemRef/Transforms/MemorySlotInterfacesImpl.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/AsmState.h"
#include "mlir/IR/Diagnostics.h"
#include "mlir/IR/PatternMatch.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Target/LLVMIR/Dialect/Builtin/BuiltinToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Dialect/LLVMIR/LLVMToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Export.h"
#include "mlir/Target/Wasm/WasmImporter.h"
#include "mlir/Transforms/Passes.h"
#include "mlir/Transforms/RegionUtils.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/TargetParser/Host.h"

#include <array>
#include <chrono>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace mlir;
using namespace llvm;

namespace {
enum class Stage {
  Run,
  Import,
  Raised,
  Promoted,
  Prepared,
  CPS,
  Functions,
  LLVMIR
};
enum class Backend { Direct, CPS, Hybrid };
enum class Granularity { Block, Instruction };
enum class Dispatch { Fine, Mixed };
using Clock = std::chrono::steady_clock;
struct GameOptions {
  uint64_t budget = 256;
  std::optional<Clock::time_point> compileStart;
};

// Select the scalar entry before raising unused declarations into initializers.
LogicalResult selectEntry(ModuleOp module, StringRef name) {
  auto entry = module.lookupSymbol<wasmssa::FuncOp>(name);
  if (!entry || entry.isExternal() || !entry.getExported())
    return module.emitError("SRF4 needs a defined exported entry");
  if (entry.getNumArguments() != 1 || entry.getNumResults() != 1 ||
      !entry.getArgumentTypes().front().isSignlessInteger(32) ||
      !entry.getResultTypes().front().isSignlessInteger(32))
    return entry.emitError("SRF4 driver requires an (i32) -> i32 entry");
  for (Operation &op : llvm::make_early_inc_range(*module.getBody()))
    if (&op != entry.getOperation())
      op.erase();
  return success();
}

// Remove impossible incoming edges before mem2reg can introduce poison. Keep
// reachable forwarders intact for the later coarse/fine outlining experiments.
void pruneUnreachableCFG(ModuleOp module) {
  IRRewriter rewriter(module.getContext());
  for (auto function : module.getOps<func::FuncOp>())
    (void)eraseUnreachableBlocks(rewriter, function->getRegions());
}

std::unique_ptr<llvm::Module> compileToLLVMIR(ModuleOp module,
                                              llvm::LLVMContext &llvmContext) {
  // The caller supplies the verified, pruned prepared CFG or its materialized
  // CPS functions. Reachability cleanup belongs to preparation, before mem2reg.
  mlir::PassManager pm(module.getContext());
  pm.addPass(srf4::createLowerToLLVMPass());
  if (failed(pm.run(module)))
    return nullptr;

  llvm::StringSet<> nativeSteps;
  for (auto function : module.getOps<LLVM::LLVMFuncOp>())
    if (function->hasAttr("srf4.native_step"))
      nativeSteps.insert(function.getSymName());
  auto llvmModule = translateModuleToLLVMIR(module, llvmContext, "srf4");
  if (!llvmModule)
    return nullptr;
  llvmModule->setTargetTriple(llvm::Triple(llvm::sys::getProcessTriple()));
  // Typed baseline calls remain deliberately recursive. Uniform native steps
  // use mandatory tail calls, so they must not inherit the baseline tail ban.
  for (llvm::Function &function : *llvmModule) {
    if (function.isDeclaration())
      continue;
    function.addFnAttr(llvm::Attribute::NoInline);
    if (!nativeSteps.contains(function.getName()))
      function.addFnAttr("disable-tail-calls", "true");
  }
  if (llvm::verifyModule(*llvmModule, &llvm::errs())) {
    module.emitError("LLVM verification failed after SRF4 conversion");
    return nullptr;
  }
  return llvmModule;
}

LogicalResult prepare(ModuleOp module, Stage stage, Backend backend,
                      StringRef entry, Granularity granularity,
                      bool withContext, srf4::NativeOptions nativeOptions) {
  if (stage == Stage::Import)
    return success();
  if (failed(selectEntry(module, entry)))
    return failure();
  mlir::PassManager pm(module.getContext());
  pm.addNestedPass<wasmssa::FuncOp>(towerRuntime::createInstrumentWasmBudget());
  pm.addPass(srf4::createIdentifyChargesPass());
  pm.addPass(createRaiseMeteredWasm());
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::Raised)
    return success();
  pm.clear();
  pruneUnreachableCFG(module);
  pm.addPass(createMem2Reg({.enableRegionSimplification = false}));
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::Promoted)
    return success();
  pm.clear();
  if (withContext) {
    towerRuntime::ThreadTowerRuntimeContextOptions options;
    options.preserveBudgetMarkers = true;
    pm.addPass(towerRuntime::createThreadTowerRuntimeContext(options));
  }
  if (granularity == Granularity::Instruction)
    pm.addPass(srf4::createFormInstructionCFGPass());
  pm.addPass(srf4::createVerifyPromotedLocalsPass());
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::Prepared)
    return success();
  if (backend == Backend::Direct && stage != Stage::CPS &&
      stage != Stage::Functions)
    return success();
  pm.clear();
  pm.addPass(srf4::createOutlineCPSPass());
  if (backend == Backend::Hybrid) {
    pm.addPass(srf4::createPlanContinuationLayoutsPass());
    if (nativeOptions.mixed)
      pm.addPass(srf4::createPlanHighBlocksPass());
  }
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::CPS)
    return success();
  pm.clear();
  pm.addPass(backend == Backend::Hybrid
                 ? srf4::createLowerNativeCPSPass(nativeOptions)
                 : srf4::createCPSToFunctionsPass());
  return pm.run(module);
}

// The pointer-only context boundary avoids calling LLVM aggregate-return ABIs
// from C++. Both direct and ordinary-CPS entries use this scalar host adapter.
FailureOr<std::string> addHostAdapter(llvm::Module &module, StringRef entryName,
                                      bool withContext) {
  LLVMContext &context = module.getContext();
  auto *i32 = llvm::Type::getInt32Ty(context);
  auto *ptr = llvm::PointerType::getUnqual(context);
  auto *contextType =
      llvm::StructType::get(context, {ptr, llvm::Type::getInt64Ty(context)});
  SmallVector<llvm::Type *> guestInputs{i32};
  llvm::Type *resultType = i32;
  if (withContext) {
    guestInputs.push_back(contextType);
    resultType = llvm::StructType::get(context, {i32, contextType});
  }
  auto *entry = module.getFunction(entryName);
  auto *guestType = llvm::FunctionType::get(resultType, guestInputs, false);
  if (!entry || entry->isDeclaration() ||
      entry->getFunctionType() != guestType) {
    errs() << "srf4-driver: native entry requires one i32 input and result\n";
    return failure();
  }
  auto *adapter = llvm::Function::Create(
      llvm::FunctionType::get(i32, {i32, ptr}, false),
      llvm::GlobalValue::ExternalLinkage, "__srf4_host_adapter", module);
  adapter->addFnAttr(llvm::Attribute::NoInline);
  adapter->addFnAttr("disable-tail-calls", "true");
  llvm::IRBuilder<> builder(
      llvm::BasicBlock::Create(context, "entry", adapter));
  SmallVector<llvm::Value *> arguments{adapter->getArg(0)};
  if (withContext)
    arguments.push_back(builder.CreateLoad(contextType, adapter->getArg(1)));
  auto *result = builder.CreateCall(guestType, entry, arguments);
  result->setTailCallKind(llvm::CallInst::TCK_NoTail);
  if (withContext) {
    builder.CreateStore(builder.CreateExtractValue(result, 1),
                        adapter->getArg(1));
    builder.CreateRet(builder.CreateExtractValue(result, 0));
  } else {
    builder.CreateRet(result);
  }
  if (llvm::verifyModule(module, &errs()))
    return failure();
  return adapter->getName().str();
}

LogicalResult runGame(const srf4_runtime::ProgramDescriptor &program,
                      const GameOptions &options, raw_ostream &out) {
  srf4_runtime::InstanceState identity;
  srf4_runtime::Context context{&identity, 0};
  std::optional<srf4_runtime::Execution> execution;
  std::array<int32_t, 20> results;
  int32_t completed = -1;
  std::string error;
  auto start = Clock::now();
  double compileMilliseconds = options.compileStart
                                   ? std::chrono::duration<double, std::milli>(
                                         start - *options.compileStart)
                                         .count()
                                   : 0;
  for (uint32_t tick = 0; tick < results.size(); ++tick) {
    // A zero tick does not enter even the administrative prefix. A suspended
    // call retains its original input; only Start sees the current tick.
    if (options.budget) {
      srf4_runtime::RunOptions run{.fuel = options.budget};
      bool ok;
      if (execution) {
        ok = execution->resume(run, error);
      } else {
        execution.emplace(program, context);
        ok = execution->start(std::span<const uint32_t>(&tick, 1), run, error);
      }
      if (!ok) {
        errs() << "srf4-driver: " << error << '\n';
        return failure();
      }
      if (execution->state().status == srf4_runtime::Status::Finished) {
        completed = static_cast<int32_t>(execution->state().result);
        context = execution->state().context;
        execution.reset(); // A new invocation starts on a later tick.
      }
    }
    results[tick] = completed;
  }
  double runMilliseconds =
      std::chrono::duration<double, std::milli>(Clock::now() - start).count();
  out << "Fibonacci game 4!\ngame  user\n";
  int32_t current = 0, next = 1;
  for (int32_t result : results) {
    out << format("%4d%6d\n", current, result);
    int32_t sum = current + next;
    current = next;
    next = sum;
  }
  if (options.compileStart)
    errs() << json::Value(json::Object{{"compile_ms", compileMilliseconds},
                                       {"run_ms", runMilliseconds}})
           << '\n';
  return success();
}

LogicalResult runNative(std::unique_ptr<llvm::Module> &module,
                        std::unique_ptr<LLVMContext> &context, StringRef entry,
                        uint32_t argument, bool withContext,
                        bool observeContext, StringRef nativeDescriptor,
                        bool statistics, bool step, ArrayRef<uint64_t> budgets,
                        const std::optional<GameOptions> &game,
                        raw_ostream &out) {
  // Keep Module destruction before LLVMContext on pre-JIT failures.
  std::string adapterName;
  if (nativeDescriptor.empty()) {
    auto adapter = addHostAdapter(*module, entry, withContext);
    if (failed(adapter))
      return failure();
    adapterName = *adapter;
  }
  if (InitializeNativeTarget() || InitializeNativeTargetAsmPrinter()) {
    errs() << "srf4-driver: could not initialize the native LLVM target\n";
    return failure();
  }
  ExitOnError check("srf4-driver: ");
  auto target = check(orc::JITTargetMachineBuilder::detectHost());
  target.setCodeGenOptLevel(CodeGenOptLevel::None);
  auto jit = check(orc::LLJITBuilder()
                       .setJITTargetMachineBuilder(std::move(target))
                       .create());
  check(jit->addIRModule(
      orc::ThreadSafeModule(std::move(module), std::move(context))));
  const srf4_runtime::ProgramDescriptor *program = nullptr;
  orc::ExecutorAddr invoke;
  if (!nativeDescriptor.empty())
    program = check(jit->lookup(nativeDescriptor))
                  .toPtr<const srf4_runtime::ProgramDescriptor *>();
  else
    invoke = check(jit->lookup(adapterName));
  if (game)
    return runGame(*program, *game, out);

  srf4_runtime::InstanceState identity;
  srf4_runtime::Context valueContext{&identity, 0};
  uint32_t result = 0;
  bool finished = true;
  uint64_t observations = 0;
  json::Object output;
  if (program) {
    srf4_runtime::Execution execution(*program, valueContext);
    std::string error;
    auto fail = [&]() {
      errs() << "srf4-driver: " << error << '\n';
      return failure();
    };
    std::vector<uint32_t> words;
    auto snapshot = [&]() -> FailureOr<json::Object> {
      const auto &saved = execution.state();
      json::Object state{{"context_count", saved.context.observations}};
      if (saved.status == srf4_runtime::Status::Suspended) {
        if (!execution.activeWords(words, error))
          return failure();
        state["point"] = saved.point;
        state["instruction_id"] = program->points[saved.point].instructionId;
        state["payload"] = json::Array(words);
      }
      return state;
    };
    auto arguments = std::span<const uint32_t>(&argument, 1);
    if (!budgets.empty()) {
      json::Array ticks;
      for (uint64_t budget : budgets) {
        srf4_runtime::RunOptions options{.fuel = budget};
        bool ok = ticks.empty() ? execution.start(arguments, options, error)
                                : execution.resume(options, error);
        if (!ok)
          return fail();
        auto state = snapshot();
        if (failed(state))
          return fail();
        const auto &saved = execution.state();
        finished = saved.status == srf4_runtime::Status::Finished;
        (*state)["status"] = finished ? "finished" : "suspended";
        (*state)["budget"] = budget;
        (*state)["fuel"] = saved.fuel;
        if (statistics)
          (*state)["high_entries"] = saved.highEntries;
        if (finished)
          (*state)["result"] = saved.result;
        ticks.push_back(std::move(*state));
        if (finished)
          break;
      }
      output["status"] = finished ? "finished" : "suspended";
      output["ticks"] = std::move(ticks);
    } else {
      srf4_runtime::RunOptions options{.stopAtDispatch = step};
      if (!execution.start(arguments, options, error))
        return fail();
      if (step) {
        json::Array stops;
        while (execution.state().status == srf4_runtime::Status::Suspended) {
          auto state = snapshot();
          if (failed(state))
            return fail();
          stops.push_back(std::move(*state));
          if (!execution.resume(options, error))
            return fail();
        }
        output["stops"] = std::move(stops);
      }
    }
    const auto &saved = execution.state();
    if (finished)
      result = saved.result;
    observations = saved.context.observations;
    if (statistics) {
      output["overflow_words"] = program->overflowWords;
      output["overflow_allocations"] = execution.overflowAllocations();
      if (!budgets.empty())
        output["high_entries"] = saved.highEntries;
    }
  } else {
    using Adapter = uint32_t (*)(uint32_t, srf4_runtime::Context *);
    result = invoke.toPtr<Adapter>()(argument, &valueContext);
    if (valueContext.instance != &identity) {
      errs() << "srf4-driver: returned context changed instance identity\n";
      return failure();
    }
    observations = valueContext.observations;
  }
  if (!observeContext && !statistics && !step && budgets.empty()) {
    out << result << '\n';
    return success();
  }
  if (finished)
    output["result"] = result;
  if (observeContext)
    output["context_count"] = observations;
  out << formatv("{0}", json::Value(std::move(output))) << '\n';
  return success();
}
} // namespace

int main(int argc, char **argv) {
  InitLLVM init(argc, argv);
  cl::OptionCategory category("SRF4 Fibonacci prototype options");
  cl::opt<Stage> stage(
      "emit", cl::desc("Inspect a pipeline stage"),
      cl::values(
          clEnumValN(Stage::Import, "import", "Imported WasmSSA"),
          clEnumValN(Stage::Raised, "raised", "Raised CFG with shared markers"),
          clEnumValN(Stage::Promoted, "promoted", "Promoted local slots"),
          clEnumValN(Stage::Prepared, "prepared", "Local promotion checked"),
          clEnumValN(Stage::CPS, "cps", "Logical CPS"),
          clEnumValN(Stage::Functions, "functions", "Materialized functions"),
          clEnumValN(Stage::LLVMIR, "llvm-ir", "Native LLVM IR")),
      cl::init(Stage::Run), cl::cat(category));
  cl::opt<Backend> backend(
      "run", cl::desc("Native execution path"),
      cl::values(clEnumValN(Backend::Direct, "direct", "Prepared CFG"),
                 clEnumValN(Backend::CPS, "cps", "Ordinary CPS calls"),
                 clEnumValN(Backend::Hybrid, "hybrid",
                            "Native continuation dispatch")),
      cl::init(Backend::CPS), cl::cat(category));
  cl::opt<Granularity> granularity(
      "granularity", cl::desc("CPS execution unit"),
      cl::values(clEnumValN(Granularity::Block, "block", "Basic blocks"),
                 clEnumValN(Granularity::Instruction, "instruction",
                            "Shared instruction charges")),
      cl::init(Granularity::Block), cl::cat(category));
  cl::opt<Dispatch> dispatch(
      "dispatch", cl::desc("Metered dispatch strategy"),
      cl::values(
          clEnumValN(Dispatch::Fine, "fine", "Instruction blocks"),
          clEnumValN(Dispatch::Mixed, "mixed", "Affordable high blocks")),
      cl::init(Dispatch::Fine), cl::cat(category));
  cl::opt<std::string> entry("entry", cl::desc("Exported scalar entry"),
                             cl::init("fib"), cl::cat(category));
  cl::opt<std::string> argumentText("arg", cl::desc("One i32 argument"),
                                    cl::init("0"), cl::cat(category));
  cl::opt<bool> withContextOption("with-context",
                                  cl::desc("Thread an explicit value context"),
                                  cl::init(false), cl::cat(category));
  cl::opt<bool> observeContext(
      "observe-context", cl::desc("Report instruction count; implies context"),
      cl::init(false), cl::cat(category));
  cl::opt<bool> statistics(
      "runtime-stats", cl::desc("Report overflow allocation and high entries"),
      cl::init(false), cl::cat(category));
  cl::opt<bool> step("step-instructions",
                     cl::desc("Return and resume at each instruction"),
                     cl::init(false), cl::cat(category));
  cl::opt<std::string> budgetsText(
      "budgets", cl::desc("Comma-separated u64 budgets for one call"),
      cl::cat(category));
  cl::opt<bool> game("game", cl::desc("Run the 20-tick Fibonacci game"),
                     cl::init(false), cl::cat(category));
  cl::opt<std::string> gameBudget("budget",
                                  cl::desc("Instructions per game tick"),
                                  cl::init("256"), cl::cat(category));
  cl::opt<bool> timings("timings",
                        cl::desc("Report game compile_ms/run_ms on stderr"),
                        cl::init(false), cl::cat(category));
  cl::opt<std::string> outputFilename("o", cl::desc("Output file"),
                                      cl::init("-"), cl::cat(category));
  cl::opt<std::string> inputFilename(cl::Positional,
                                     cl::desc("[input.wasm | -]"), cl::Optional,
                                     cl::cat(category));
  cl::HideUnrelatedOptions(category);
  if (!cl::ParseCommandLineOptions(argc, argv, "SRF4 prototype\n", &errs()))
    return 1;
  if (!inputFilename.getNumOccurrences())
    inputFilename = SRF4_DEFAULT_WASM;
  bool hasBudgets = budgetsText.getNumOccurrences() != 0;
  if (game && (argumentText.getNumOccurrences() || hasBudgets || step ||
               observeContext || statistics)) {
    errs() << "srf4-driver: --game conflicts with per-call inputs and "
              "diagnostics\n";
    return 1;
  }
  if (gameBudget.getNumOccurrences() && !game) {
    errs() << "srf4-driver: --budget requires --game\n";
    return 1;
  }
  if (timings && (!game || stage != Stage::Run)) {
    errs() << "srf4-driver: --timings requires --game execution\n";
    return 1;
  }
  std::optional<GameOptions> gameOptions;
  if (game) {
    gameOptions.emplace();
    if (StringRef(gameBudget).getAsInteger(10, gameOptions->budget)) {
      errs() << "srf4-driver: invalid u64 game budget\n";
      return 1;
    }
    if (!dispatch.getNumOccurrences())
      dispatch = Dispatch::Mixed;
  }
  bool metered = game || hasBudgets;
  if (dispatch.getNumOccurrences() && !metered) {
    errs() << "srf4-driver: --dispatch requires --budgets or --game\n";
    return 1;
  }
  if (hasBudgets && step) {
    errs() << "srf4-driver: --budgets conflicts with --step-instructions\n";
    return 1;
  }
  std::vector<uint64_t> budgets;
  if (hasBudgets) {
    SmallVector<StringRef> values;
    StringRef(budgetsText).split(values, ',');
    for (StringRef value : values) {
      uint64_t budget;
      if (value.getAsInteger(10, budget)) {
        errs() << "srf4-driver: invalid u64 budget '" << value << "'\n";
        return 1;
      }
      budgets.push_back(budget);
    }
  }
  if (step || metered) {
    StringRef option = game         ? "--game"
                       : hasBudgets ? "--budgets"
                                    : "--step-instructions";
    if (backend.getNumOccurrences() && backend != Backend::Hybrid) {
      errs() << "srf4-driver: " << option
             << " conflicts with the selected backend\n";
      return 1;
    }
    if (granularity.getNumOccurrences() &&
        granularity != Granularity::Instruction) {
      errs() << "srf4-driver: " << option
             << " conflicts with the selected granularity\n";
      return 1;
    }
    backend = Backend::Hybrid;
    granularity = Granularity::Instruction;
  }
  if (statistics && backend != Backend::Hybrid) {
    errs() << "srf4-driver: --runtime-stats requires --run=hybrid\n";
    return 1;
  }
  int64_t signedArgument;
  if (StringRef(argumentText).getAsInteger(10, signedArgument) ||
      signedArgument < std::numeric_limits<int32_t>::min() ||
      signedArgument > std::numeric_limits<uint32_t>::max()) {
    errs() << "srf4-driver: invalid i32 argument '" << argumentText << "'\n";
    return 1;
  }
  if (timings)
    gameOptions->compileStart = Clock::now();
  std::string error;
  auto input = openInputFile(inputFilename, &error);
  if (!input) {
    errs() << "srf4-driver: cannot open input: " << error << '\n';
    return 1;
  }
  DialectRegistry registry;
  registry.insert<arith::ArithDialect, cf::ControlFlowDialect,
                  func::FuncDialect, memref::MemRefDialect,
                  wasmssa::WasmSSADialect, towerRuntime::TowerRuntimeDialect>();
  memref::registerMemorySlotInterfacesExternalModels(registry);
  registerBuiltinDialectTranslation(registry);
  registerLLVMDialectTranslation(registry);
  MLIRContext context(registry);
  SourceMgr source;
  source.AddNewSourceBuffer(std::move(input), SMLoc());
  auto module = wasm::importWebAssemblyToModule(source, &context);
  // The base importer leaves a handler borrowing its destroyed parser. This
  // consuming handler reports later errors before they reach that handler.
  SourceMgrDiagnosticHandler diagnostics(source, &context);
  if (!module || failed(verify(*module)))
    return 1;
  bool withContext =
      withContextOption || observeContext || backend == Backend::Hybrid;
  if (failed(prepare(*module, stage, backend, entry, granularity, withContext,
                     {.metered = metered,
                      .mixed = dispatch == Dispatch::Mixed,
                      .statistics = statistics && metered})))
    return 1;
  auto output = openOutputFile(outputFilename, &error);
  if (!output) {
    errs() << "srf4-driver: cannot open output: " << error << '\n';
    return 1;
  }
  if (stage == Stage::Run || stage == Stage::LLVMIR) {
    std::string nativeDescriptor;
    if (backend == Backend::Hybrid)
      nativeDescriptor =
          (*module)
              ->getAttrOfType<FlatSymbolRefAttr>("srf4.native_descriptor")
              .getValue()
              .str();
    auto llvmContext = std::make_unique<LLVMContext>();
    auto llvmModule = compileToLLVMIR(*module, *llvmContext);
    if (!llvmModule)
      return 1;
    if (stage == Stage::LLVMIR)
      llvmModule->print(output->os(), nullptr);
    else if (failed(runNative(llvmModule, llvmContext, entry,
                              static_cast<uint32_t>(signedArgument),
                              withContext, observeContext, nativeDescriptor,
                              statistics, step, budgets, gameOptions,
                              output->os())))
      return 1;
  } else {
    module->print(output->os());
    output->os() << '\n';
  }
  output->keep();
  return 0;
}
