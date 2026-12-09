// Inspect and execute the Fibonacci CPS pipeline stages.

#include "jit-calc-mlir/Conversion/Passes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/IR/TowerRuntimeDialect.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Conversion/ArithToLLVM/ArithToLLVM.h"
#include "mlir/Conversion/ControlFlowToLLVM/ControlFlowToLLVM.h"
#include "mlir/Conversion/FuncToLLVM/ConvertFuncToLLVMPass.h"
#include "mlir/Conversion/ReconcileUnrealizedCasts/ReconcileUnrealizedCasts.h"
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
enum class Backend { Direct, CPS };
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

// Charge/checkpoint markers have served their grouping purpose. Context
// increments are already explicit; checkpoints carry no additional charge.
static void eraseInstructionMarkers(ModuleOp module) {
  SmallVector<Operation *> markers;
  module.walk([&](Operation *op) {
    if (isa<towerRuntime::ChargeOp, towerRuntime::CheckpointOp>(op))
      markers.push_back(op);
  });
  for (Operation *marker : markers)
    marker->erase();
}

std::unique_ptr<llvm::Module> compileToLLVMIR(ModuleOp module,
                                              llvm::LLVMContext &llvmContext) {
  // The caller supplies the verified, pruned prepared CFG or its materialized
  // CPS functions. Reachability cleanup belongs to preparation, before mem2reg.

  eraseInstructionMarkers(module);
  mlir::PassManager pm(module.getContext());
  // Convert the supported dialects explicitly. The generic ConvertToLLVM
  // pass queries conversion interfaces on every loaded dialect, including
  // unrelated dialects loaded by raising and promotion. These standard passes
  // depend only on the supported IR and introduce no optimization or inlining.
  pm.addPass(createArithToLLVMConversionPass());
  pm.addPass(createConvertControlFlowToLLVMPass());
  pm.addPass(createConvertFuncToLLVMPass());
  pm.addPass(createReconcileUnrealizedCastsPass());
  if (failed(pm.run(module)))
    return nullptr;

  auto llvmModule = translateModuleToLLVMIR(module, llvmContext, "srf4");
  if (!llvmModule)
    return nullptr;
  llvmModule->setTargetTriple(llvm::Triple(llvm::sys::getProcessTriple()));
  // Keep the reference functions uninlined and without optional tail calls.
  for (llvm::Function &function : *llvmModule) {
    if (function.isDeclaration())
      continue;
    function.addFnAttr(llvm::Attribute::NoInline);
    function.addFnAttr("disable-tail-calls", "true");
  }
  if (llvm::verifyModule(*llvmModule, &llvm::errs())) {
    module.emitError("LLVM verification failed after SRF4 conversion");
    return nullptr;
  }
  return llvmModule;
}

LogicalResult prepare(ModuleOp module, Stage stage, Backend backend,
                      StringRef entry) {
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
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::CPS)
    return success();
  pm.clear();
  pm.addPass(srf4::createCPSToFunctionsPass());
  return pm.run(module);
}

LogicalResult runNative(std::unique_ptr<llvm::Module> &module,
                        std::unique_ptr<LLVMContext> &context, StringRef entry,
                        uint32_t argument, raw_ostream &out) {
  // Retain Module-before-LLVMContext destruction on early validation failures.
  auto *i32 = llvm::Type::getInt32Ty(*context);
  auto *function = module->getFunction(entry);
  if (!function || function->isDeclaration() ||
      function->getFunctionType() !=
          llvm::FunctionType::get(i32, {i32}, false)) {
    errs() << "srf4-driver: native entry requires one i32 input and result\n";
    return failure();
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
  auto invoke = check(jit->lookup(entry)).toPtr<uint32_t (*)(uint32_t)>();
  out << invoke(argument) << '\n';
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
                 clEnumValN(Backend::CPS, "cps", "Ordinary CPS calls")),
      cl::init(Backend::CPS), cl::cat(category));

  cl::opt<std::string> entry("entry", cl::desc("Exported scalar entry"),
                             cl::init("fib"), cl::cat(category));
  cl::opt<std::string> argumentText("arg", cl::desc("One i32 argument"),
                                    cl::init("0"), cl::cat(category));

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
  int64_t signedArgument;
  if (StringRef(argumentText).getAsInteger(10, signedArgument) ||
      signedArgument < std::numeric_limits<int32_t>::min() ||
      signedArgument > std::numeric_limits<uint32_t>::max()) {
    errs() << "srf4-driver: invalid i32 argument '" << argumentText << "'\n";
    return 1;
  }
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
  if (failed(prepare(*module, stage, backend, entry)))
    return 1;
  auto output = openOutputFile(outputFilename, &error);
  if (!output) {
    errs() << "srf4-driver: cannot open output: " << error << '\n';
    return 1;
  }
  if (stage == Stage::Run || stage == Stage::LLVMIR) {
    auto llvmContext = std::make_unique<LLVMContext>();
    auto llvmModule = compileToLLVMIR(*module, *llvmContext);
    if (!llvmModule)
      return 1;
    if (stage == Stage::LLVMIR)
      llvmModule->print(output->os(), nullptr);
    else if (failed(runNative(llvmModule, llvmContext, entry,
                              static_cast<uint32_t>(signedArgument),
                              output->os())))
      return 1;
  } else {
    module->print(output->os());
    output->os() << '\n';
  }
  output->keep();
  return 0;
}
