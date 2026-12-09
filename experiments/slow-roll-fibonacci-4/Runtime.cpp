// Manage start/resume calls and one reusable overflow allocation per
// invocation.

#include "Execution.h"
#include <new>

namespace srf4_runtime {

Execution::Execution(const ProgramDescriptor &program, Context context)
    : program(program), instance(context.instance), invocation{context} {}

bool Execution::start(std::span<const uint32_t> arguments, RunOptions options,
                      std::string &error) {
  error.clear();
  if (invocation.status != Status::Ready) {
    error = "execution has already started";
    return false;
  }
  if (!program.start || !program.resume || !program.points ||
      !program.pointCount || program.entryPoint >= program.pointCount) {
    error = "native program has an invalid entry or point table";
    return false;
  }
  if (arguments.size() != program.guestArguments) {
    error = "native entry argument count does not match the program";
    return false;
  }
  if (!validateOptions(options, error))
    return false;
  if (program.overflowWords) {
    overflow.reset(new (std::nothrow) uint32_t[program.overflowWords]{});
    if (!overflow) {
      error = "cannot allocate native overflow storage";
      return false;
    }
    ++allocationCount;
  }
  invocation.overflow = overflow.get();
  invocation.stopAtDispatch = options.stopAtDispatch;
  invocation.fuel = options.fuel.value_or(0);
  program.start(&invocation, arguments.data());
  return validateState(/*requireSuspended=*/false, error);
}

bool Execution::resume(RunOptions options, std::string &error) {
  error.clear();
  if (!validateState(/*requireSuspended=*/true, error) ||
      !validateOptions(options, error))
    return false;
  invocation.stopAtDispatch = options.stopAtDispatch;
  invocation.fuel = options.fuel.value_or(0);
  // The generated pointer-only wrapper reloads the saved bundle. Metered code
  // checks fuel before entering it; unmetered code enters the saved block once.
  // Its internal aggregate ABI is never called from C++.
  program.resume(&invocation);
  return validateState(/*requireSuspended=*/false, error);
}

bool Execution::validateOptions(RunOptions options, std::string &error) const {
  if (options.stopAtDispatch && options.fuel.has_value()) {
    error = "diagnostic stops cannot be combined with fuel";
    return false;
  }
  if (bool(program.flags & Metered) != options.fuel.has_value()) {
    error = "fuel must be supplied exactly for metered programs";
    return false;
  }
  return true;
}

bool Execution::validateState(bool requireSuspended, std::string &error) const {
  if (requireSuspended && invocation.status != Status::Suspended) {
    error = "execution has no suspended continuation";
    return false;
  }
  if (invocation.status != Status::Suspended &&
      invocation.status != Status::Finished) {
    error = "native invocation returned without suspending or finishing";
    return false;
  }
  if (invocation.program != &program) {
    error = "native invocation changed program identity";
    return false;
  }
  if (invocation.context.instance != instance) {
    error = "native invocation changed instance identity";
    return false;
  }
  if (invocation.overflow != overflow.get()) {
    error = "native invocation changed overflow storage";
    return false;
  }
  if (invocation.status == Status::Finished)
    return true;
  if (invocation.point >= program.pointCount ||
      (program.points[invocation.point].flags & Administrative)) {
    error = "saved continuation is not a runnable program point";
    return false;
  }
  if (uint64_t(program.points[invocation.point].scalarWords) >
      uint64_t(program.overflowWords) + 2) {
    error = "saved payload exceeds the program's overflow capacity";
    return false;
  }
  return true;
}

bool Execution::activeWords(std::vector<uint32_t> &words,
                            std::string &error) const {
  error.clear();
  if (!validateState(/*requireSuspended=*/true, error))
    return false;
  uint32_t count = program.points[invocation.point].scalarWords;
  words.clear();
  words.reserve(count);
  if (count)
    words.push_back(invocation.inline0);
  if (count > 1)
    words.push_back(invocation.inline1);
  if (count > 2)
    words.insert(words.end(), invocation.overflow,
                 invocation.overflow + (count - 2));
  return true;
}

} // namespace srf4_runtime
