// Import, meter, and compile Wasm for the cooperative Fibonacci game.

#include "TowerRuntime/TowerRuntime.h"
#include "jit-calc-mlir/Conversion/Passes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Conversion/ArithToLLVM/ArithToLLVM.h"
#include "mlir/Conversion/ControlFlowToLLVM/ControlFlowToLLVM.h"
#include "mlir/Conversion/ConvertToLLVM/ToLLVMPass.h"
#include "mlir/Conversion/FuncToLLVM/ConvertFuncToLLVM.h"
#include "mlir/Conversion/MathToLLVM/MathToLLVM.h"
#include "mlir/Conversion/MemRefToLLVM/MemRefToLLVM.h"
#include "mlir/Conversion/ReconcileUnrealizedCasts/ReconcileUnrealizedCasts.h"
#include "mlir/Conversion/SCFToControlFlow/SCFToControlFlow.h"
#include "mlir/Conversion/UBToLLVM/UBToLLVM.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/AsmState.h"
#include "mlir/IR/SymbolTable.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Target/LLVMIR/Dialect/Builtin/BuiltinToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Dialect/LLVMIR/LLVMToLLVMIRTranslation.h"
#include "mlir/Target/LLVMIR/Export.h"
#include "mlir/Target/Wasm/WasmImporter.h"
#include "mlir/Transforms/Passes.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/TargetParser/Host.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

using namespace mlir;
using namespace llvm;

namespace {
enum class Stage { Game, Import, Instrument, Shim, LLVMIR };

LogicalResult preparePlayerModule(ModuleOp module, Stage stage,
                                  StringRef entryName) {
  if (stage == Stage::Import)
    return success();

  mlir::PassManager pm(module.getContext());
  pm.addNestedPass<wasmssa::FuncOp>(towerRuntime::createInstrumentWasmBudget());
  if (stage != Stage::Instrument) {
    pm.addPass(createRaiseMeteredWasm());
    pm.addPass(towerRuntime::createThreadTowerRuntimeContext());
  }
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::Instrument)
    return success();

  auto entry = module.lookupSymbol<func::FuncOp>(entryName);
  if (!entry)
    return module.emitError() << "no function named @" << entryName;
  // The game supplies one i32 input slot and one i32 output slot. The trailing
  // context result is discarded by the shim. LLVM export leaves the host and
  // its argument layout up to the caller.
  if (stage == Stage::Game &&
      (entry.getNumArguments() != 2 ||
       !entry.getArgumentTypes()[0].isSignlessInteger(32) ||
       entry.getNumResults() != 2 ||
       !entry.getResultTypes()[0].isSignlessInteger(32)))
    return entry.emitOpError("the game requires a single i32 input and result");
  pm.clear();
  pm.addPass(
      towerRuntime::createShimFunction({.functionToShim = entryName.str()}));
  return pm.run(module);
}

// Raising Wasm memory emits module-level calls to () -> () initializers.
// Move these calls into the native constructor list, preserving their order.
void materializeInitializers(ModuleOp module) {
  OpBuilder builder(module.getBodyRegion());
  SmallVector<mlir::Attribute> ctors, priorities, data;
  for (auto call : llvm::make_early_inc_range(module.getOps<LLVM::CallOp>())) {
    ctors.push_back(call.getCalleeAttr());
    priorities.push_back(builder.getI32IntegerAttr(priorities.size()));
    data.push_back(LLVM::ZeroAttr::get(module.getContext()));
    call.erase();
  }
  if (!ctors.empty()) {
    builder.setInsertionPointToEnd(module.getBody());
    LLVM::GlobalCtorsOp::create(
        builder, module.getLoc(), builder.getArrayAttr(ctors),
        builder.getArrayAttr(priorities), builder.getArrayAttr(data));
  }
}

std::unique_ptr<llvm::Module> compileToLLVMIR(ModuleOp module,
                                              LLVMContext &llvmContext) {
  mlir::PassManager pm(module.getContext());
  pm.addPass(createTowerRuntimeToLLVMConversionPass());
  pm.addPass(createSCFToControlFlowPass());
  // The pinned raiser can leave unreachable branch-only blocks. Remove them
  // before the common dialect conversion, which can otherwise leave CF ops.
  pm.addPass(createCanonicalizerPass());
  pm.addPass(createConvertToLLVMPass());
  pm.addPass(createReconcileUnrealizedCastsPass());
  if (failed(pm.run(module)))
    return nullptr;

  materializeInitializers(module);

  auto llvmModule = translateModuleToLLVMIR(module, llvmContext, "srf3");
  if (llvmModule)
    llvmModule->setTargetTriple(Triple(sys::getProcessTriple()));
  return llvmModule;
}

// Run one player invocation across as many game ticks as it needs.
class PlayerTask {
public:
  using Entry = void (*)(TowerRuntimeContext *, void *, void *);
  PlayerTask(Entry entry, uint64_t budget) : entry(entry), budget(budget) {}

  // The coroutine and its context hold pointers to storage in this object.
  PlayerTask(const PlayerTask &) = delete;
  PlayerTask &operator=(const PlayerTask &) = delete;

  void tick(int32_t nextInput) {
    // A zero-budget tick must not even hand control to the player stack.
    if (budget == 0)
      return;
    if (!task) {
      // A suspended invocation keeps its original input across ticks.
      task.emplace(stack.data(), stack.size(), budget);
      input = nextInput;
      start(&task->ctx, entry, &input, &output);
    }
    if (swap(task->ctx.main, task->ctx.thread)) {
      completed = output;
      task.reset();
    }
  }

  int32_t result() const { return completed; }

private:
  Entry entry;
  uint64_t budget;
  std::array<uint8_t, 8 * 1024> stack{};
  int32_t input = -1, output = -1, completed = -1;
  std::optional<CPPTowerRuntimeContext> task;
};

int fastFib(int n) {
  int a = 0, b = 1;
  for (int i = 0; i < n; ++i) {
    int next = a + b;
    a = b;
    b = next;
  }
  return a;
}

LogicalResult runGame(orc::ThreadSafeModule module, StringRef shimName,
                      uint64_t budget, raw_ostream &out) {
  if (InitializeNativeTarget() || InitializeNativeTargetAsmPrinter()) {
    errs() << "Could not initialize the native LLVM target\n";
    return failure();
  }

  ExitOnError check("srf3-driver: ");
  auto jit = check(orc::LLJITBuilder().create());
  check(jit->getMainJITDylib().define(orc::absoluteSymbols({
      {jit->mangleAndIntern("swap"),
       {orc::ExecutorAddr::fromPtr(swap), JITSymbolFlags::Exported}},
  })));
  check(jit->addIRModule(std::move(module)));
  // The JIT must run the same module constructors as the linked AOT path.
  check(jit->initialize(jit->getMainJITDylib()));
  auto entry = check(jit->lookup(shimName)).toPtr<PlayerTask::Entry>();

  PlayerTask player(entry, budget);
  out << "Fibonacci game 3!\n"
      << "game  user\n";
  for (int tick = 0; tick < 20; ++tick) {
    player.tick(tick);
    out << format("%4d%6d\n", fastFib(tick), player.result());
  }
  check(jit->deinitialize(jit->getMainJITDylib()));
  return success();
}
} // namespace

int main(int argc, char **argv) {
  InitLLVM init(argc, argv);
  cl::OptionCategory category("SRF3 options");
  cl::opt<Stage> stage(
      "emit", cl::desc("Print an IR stage instead of running the game"),
      cl::values(clEnumValN(Stage::Import, "import", "Imported WasmSSA"),
                 clEnumValN(Stage::Instrument, "instrument", "Metered WasmSSA"),
                 clEnumValN(Stage::Shim, "shim", "Context threading and shim"),
                 clEnumValN(Stage::LLVMIR, "llvm-ir", "LLVM IR")),
      cl::init(Stage::Game), cl::cat(category));
  cl::opt<std::string> entry("entry",
                             cl::desc("Function to shim (default: fib)"),
                             cl::init("fib"), cl::cat(category));
  cl::opt<uint64_t> budget(
      "budget", cl::desc("Instructions per game tick (default: 256)"),
      cl::init(256), cl::cat(category));
  cl::opt<std::string> outputFilename(
      "o", cl::desc("Output file (default: stdout)"), cl::value_desc("file"),
      cl::init("-"), cl::cat(category));
  cl::opt<std::string> inputFilename(cl::Positional,
                                     cl::desc("[input.wasm | -]"), cl::Optional,
                                     cl::cat(category));
  cl::HideUnrelatedOptions(category);
  if (!cl::ParseCommandLineOptions(
          argc, argv, "SRF3 Fibonacci game and IR export\n", &errs()))
    return 1;
  if (inputFilename.getNumOccurrences() == 0)
    inputFilename = stage == Stage::Game ? SRF3_DEFAULT_WASM : "-";

  std::string errorMessage;
  auto input = openInputFile(inputFilename, &errorMessage);
  if (!input) {
    errs() << "Error opening input file: " << errorMessage << '\n';
    return 1;
  }

  DialectRegistry registry;
  arith::registerConvertArithToLLVMInterface(registry);
  cf::registerConvertControlFlowToLLVMInterface(registry);
  registerConvertFuncToLLVMInterface(registry);
  registerConvertMathToLLVMInterface(registry);
  registerConvertMemRefToLLVMInterface(registry);
  ub::registerConvertUBToLLVMInterface(registry);
  registerBuiltinDialectTranslation(registry);
  registerLLVMDialectTranslation(registry);
  MLIRContext context(registry);
  context.loadDialect<wasmssa::WasmSSADialect>();
  SourceMgr sourceMgr;
  sourceMgr.AddNewSourceBuffer(std::move(input), SMLoc());
  SourceMgrDiagnosticHandler diagnosticHandler(sourceMgr, &context);
  OwningOpRef<ModuleOp> module =
      wasm::importWebAssemblyToModule(sourceMgr, &context);
  if (!module) {
    errs() << "Failed to import WebAssembly module\n";
    return 1;
  }

  std::string shimName = entry.getValue() + "_shim";
  if (failed(preparePlayerModule(*module, stage, entry)))
    return 1;

  auto output = openOutputFile(outputFilename, &errorMessage);
  if (!output) {
    errs() << "Error opening output file: " << errorMessage << '\n';
    return 1;
  }
  if (stage == Stage::LLVMIR || stage == Stage::Game) {
    auto llvmContext = std::make_unique<LLVMContext>();
    auto llvmModule = compileToLLVMIR(*module, *llvmContext);
    if (!llvmModule)
      return 1;
    if (stage == Stage::LLVMIR) {
      llvmModule->print(output->os(), nullptr);
    } else if (failed(runGame(orc::ThreadSafeModule(std::move(llvmModule),
                                                    std::move(llvmContext)),
                              shimName, budget, output->os()))) {
      return 1;
    }
  } else {
    module->print(output->os());
    output->os() << '\n';
  }
  output->keep();
  return 0;
}
