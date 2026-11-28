// Import Wasm into MLIR and optionally prepare a metered Fibonacci shim.

#include "jit-calc-mlir/Conversion/Passes.h"
#include "jit-calc-mlir/Dialect/TowerRuntime/Transforms/Passes.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/AsmState.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Target/Wasm/WasmImporter.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/ToolOutputFile.h"

using namespace mlir;
using namespace llvm;

namespace {
enum class Stage { Import, Instrument, Shim };

LogicalResult preparePlayerModule(ModuleOp module, Stage stage) {
  if (stage == Stage::Import)
    return success();

  PassManager pm(module.getContext());
  pm.addNestedPass<wasmssa::FuncOp>(towerRuntime::createInstrumentWasmBudget());
  if (stage == Stage::Shim) {
    pm.addPass(createRaiseMeteredWasm());
    pm.addPass(towerRuntime::createThreadTowerRuntimeContext());
  }
  if (failed(pm.run(module)))
    return failure();
  if (stage == Stage::Instrument)
    return success();

  // Validate the threaded entry before asking the shim pass to unpack its ABI.
  auto fib = module.lookupSymbol<func::FuncOp>("fib");
  if (!fib || fib.isExternal() || fib.getNumArguments() == 0 ||
      !isa<towerRuntime::ContextType>(fib.getArgumentTypes().front()))
    return module.emitError(
        "--stop-after=shim requires a metered @fib definition");
  if (module.lookupSymbol("fib_shim"))
    return module.emitError("cannot create shim: @fib_shim already exists");

  pm.clear();
  pm.addPass(towerRuntime::createShimFunction({.functionToShim = "fib"}));
  return pm.run(module);
}
} // namespace

int main(int argc, char **argv) {
  InitLLVM init(argc, argv);
  cl::opt<std::string> inputFilename(
      cl::Positional, cl::desc("<input Wasm file>"), cl::init("-"));
  cl::opt<std::string> outputFilename("o", cl::desc("Output filename"),
                                      cl::value_desc("filename"),
                                      cl::init("-"));
  cl::opt<Stage> stopAfter(
      "stop-after", cl::desc("Last pipeline stage to run"),
      cl::values(
          clEnumValN(Stage::Import, "import", "Print imported WasmSSA IR"),
          clEnumValN(Stage::Instrument, "instrument",
                     "Print WasmSSA IR with budget markers"),
          clEnumValN(Stage::Shim, "shim", "Print metered MLIR with fib_shim")),
      cl::init(Stage::Import));
  cl::ParseCommandLineOptions(argc, argv, "Slow-roll Fibonacci 3 driver\n");

  std::string errorMessage;
  auto input = openInputFile(inputFilename, &errorMessage);
  if (!input) {
    errs() << "Error opening input file: " << errorMessage << '\n';
    return 1;
  }

  MLIRContext context;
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

  if (failed(preparePlayerModule(*module, stopAfter)))
    return 1;

  auto output = openOutputFile(outputFilename, &errorMessage);
  if (!output) {
    errs() << "Error opening output file: " << errorMessage << '\n';
    return 1;
  }
  module->print(output->os());
  output->os() << '\n';
  output->keep();
  return 0;
}
