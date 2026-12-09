// Stable instance identity and the value context used by scalar SRF4 calls.
#ifndef JIT_CALC_EXPERIMENTS_SRF4_RUNTIME_H
#define JIT_CALC_EXPERIMENTS_SRF4_RUNTIME_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace srf4_runtime {

// The host keeps this opaque identity stable across suspended calls.
struct InstanceState {};

// Logical context is an SSA value: an update produces a new pair. Host storage
// receives the returned pair only when the invocation returns. Observations
// count diagnostic instruction entries; they impose no fuel or yield policy.
struct Context {
  InstanceState *instance = nullptr;
  uint64_t observations = 0;
};

struct ProgramDescriptor;
enum class Status : uint32_t {
  Ready = 0,
  Finished = 1,
  Suspended = 2,
  Running = 3
};

// Native transfers keep context and two payload words in arguments. Suspension
// saves their bundle here; completion publishes the result. Overflow and all
// borrowed identity/program storage must outlive a suspended invocation.
struct Invocation {
  Context context;
  uint32_t *overflow = nullptr;
  uint32_t result = 0;
  Status status = Status::Ready;
  uint32_t point = 0;
  uint32_t inline0 = 0;
  uint32_t inline1 = 0;
  uint32_t stopAtDispatch = 0;
  const ProgramDescriptor *program = nullptr;
  uint64_t fuel = 0;
  uint64_t highEntries = 0;
};

// Opaque code addresses: the internal LLVM aggregate ABI is not a C++ call ABI.
using NativeCode = void (*)();
using Start = void (*)(Invocation *, const uint32_t *);
using Resume = void (*)(Invocation *);

enum PointFlags : uint32_t { Administrative = 1, Instruction = 2 };
enum ProgramFlags : uint32_t { Metered = 1, Mixed = 2 };

// Generated code and the host share these read-only descriptor layouts. Source
// IDs are meaningful only when the Instruction flag is present. The host
// calls Start and Resume; block addresses are used only by generated tail-call
// code.
struct PointDescriptor {
  NativeCode block;
  uint32_t scalarWords;
  uint32_t flags;
  uint64_t instructionId;
  NativeCode highBlock;
  uint32_t highCost;
};

struct ProgramDescriptor {
  Start start;
  Resume resume;
  const PointDescriptor *points;
  uint32_t pointCount;
  uint32_t overflowWords;
  uint32_t guestArguments;
  uint32_t entryPoint;
  uint32_t flags;
};

static_assert(sizeof(void *) == 8, "SRF4 supports 64-bit hosts");
static_assert(std::is_standard_layout_v<InstanceState>);
static_assert(std::is_standard_layout_v<Context>);
static_assert(offsetof(Context, instance) == 0);
static_assert(offsetof(Context, observations) == 8);
static_assert(sizeof(Context) == 16);
static_assert(std::is_standard_layout_v<Invocation>);
static_assert(offsetof(Invocation, context) == 0);
static_assert(offsetof(Invocation, overflow) == 16);
static_assert(offsetof(Invocation, result) == 24);
static_assert(offsetof(Invocation, status) == 28);
static_assert(offsetof(Invocation, point) == 32);
static_assert(offsetof(Invocation, inline0) == 36);
static_assert(offsetof(Invocation, inline1) == 40);
static_assert(offsetof(Invocation, stopAtDispatch) == 44);
static_assert(offsetof(Invocation, program) == 48);
static_assert(offsetof(Invocation, fuel) == 56);
static_assert(offsetof(Invocation, highEntries) == 64);
static_assert(sizeof(Invocation) == 72);
static_assert(std::is_standard_layout_v<PointDescriptor>);
static_assert(offsetof(PointDescriptor, block) == 0);
static_assert(offsetof(PointDescriptor, scalarWords) == 8);
static_assert(offsetof(PointDescriptor, flags) == 12);
static_assert(offsetof(PointDescriptor, instructionId) == 16);
static_assert(offsetof(PointDescriptor, highBlock) == 24);
static_assert(offsetof(PointDescriptor, highCost) == 32);
static_assert(sizeof(PointDescriptor) == 40);
static_assert(std::is_standard_layout_v<ProgramDescriptor>);
static_assert(offsetof(ProgramDescriptor, start) == 0);
static_assert(offsetof(ProgramDescriptor, resume) == 8);
static_assert(offsetof(ProgramDescriptor, points) == 16);
static_assert(offsetof(ProgramDescriptor, pointCount) == 24);
static_assert(offsetof(ProgramDescriptor, overflowWords) == 28);
static_assert(offsetof(ProgramDescriptor, guestArguments) == 32);
static_assert(offsetof(ProgramDescriptor, entryPoint) == 36);
static_assert(offsetof(ProgramDescriptor, flags) == 40);
static_assert(sizeof(ProgramDescriptor) == 48);

} // namespace srf4_runtime

#endif
