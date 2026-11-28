// Import a WebAssembly binary and print the WasmSSA module.

#include "mlir/Dialect/WasmSSA/IR/WasmSSA.h"
#include "mlir/IR/AsmState.h"
#include "mlir/Support/FileUtilities.h"
#include "mlir/Target/Wasm/WasmImporter.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/ToolOutputFile.h"

using namespace mlir;
using namespace llvm;

namespace {
enum class Stage { Import };
} // namespace

int main(int argc, char **argv) {
  InitLLVM init(argc, argv);
  cl::opt<std::string> inputFilename(
      cl::Positional, cl::desc("<input Wasm file>"), cl::init("-"));
  cl::opt<std::string> outputFilename("o", cl::desc("Output filename"),
                                      cl::value_desc("filename"),
                                      cl::init("-"));
  cl::opt<Stage> stopAfter("stop-after", cl::desc("Last pipeline stage to run"),
                           cl::values(clEnumValN(Stage::Import, "import",
                                                 "Print imported WasmSSA IR")),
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
