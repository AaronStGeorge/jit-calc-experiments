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

static_assert(sizeof(void *) == 8, "SRF4 supports 64-bit hosts");
static_assert(std::is_standard_layout_v<InstanceState>);
static_assert(std::is_standard_layout_v<Context>);
static_assert(offsetof(Context, instance) == 0);
static_assert(offsetof(Context, observations) == 8);
static_assert(sizeof(Context) == 16);

} // namespace srf4_runtime

#endif
