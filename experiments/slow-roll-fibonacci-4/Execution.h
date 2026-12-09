// Own one native invocation's overflow storage and host lifecycle.
#ifndef JIT_CALC_EXPERIMENTS_SRF4_EXECUTION_H
#define JIT_CALC_EXPERIMENTS_SRF4_EXECUTION_H

#include "jit-calc-mlir/Runtime/Continuation.h"
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace srf4_runtime {

// Fuel must be present exactly for metered programs, including a zero budget.
// Each call replaces the remaining budget. Diagnostic stops cannot use fuel.
struct RunOptions {
  bool stopAtDispatch = false;
  std::optional<uint64_t> fuel;
};

// The descriptor, generated code, and instance identity are borrowed and must
// outlive this object. Guest arguments are borrowed only during start.
// A successful start/resume returns with a suspended or finished invocation.
class Execution {
public:
  Execution(const ProgramDescriptor &program, Context context);
  Execution(const Execution &) = delete;
  Execution &operator=(const Execution &) = delete;
  Execution(Execution &&) = delete;
  Execution &operator=(Execution &&) = delete;

  bool start(std::span<const uint32_t> arguments, RunOptions options,
             std::string &error);
  bool resume(RunOptions options, std::string &error);
  const Invocation &state() const { return invocation; }

  // Copy only the saved point's active scalar words. Reusing the output vector
  // lets diagnostic callers retain capacity across snapshots. Finished and
  // not-yet-started executions have no suspended payload to inspect.
  bool activeWords(std::vector<uint32_t> &words, std::string &error) const;
  uint32_t overflowAllocations() const { return allocationCount; }

private:
  bool validateOptions(RunOptions options, std::string &error) const;
  bool validateState(bool requireSuspended, std::string &error) const;

  const ProgramDescriptor &program;
  InstanceState *const instance;
  Invocation invocation;
  std::unique_ptr<uint32_t[]> overflow;
  uint32_t allocationCount = 0;
};

} // namespace srf4_runtime

#endif
