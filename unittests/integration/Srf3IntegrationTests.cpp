// Run native AOT objects emitted by SRF3 on the real TowerRuntime coroutine
// stack.

#include "TowerRuntime/TowerRuntime.h"
#include "gtest/gtest.h"

#include <array>
#include <cstdint>
#include <limits>

namespace {
extern "C" void fib_shim(TowerRuntimeContext *, void *, void *);
extern "C" void inc_shim(TowerRuntimeContext *, void *, void *);
extern "C" void calls_shim(TowerRuntimeContext *, void *, void *);
extern "C" void recurse_shim(TowerRuntimeContext *, void *, void *);
extern "C" void tick_shim(TowerRuntimeContext *, void *, void *);

constexpr int32_t sentinel = -1;
int32_t observedValue = sentinel;
unsigned observedCalls = 0;

// Bind the host callback to the module-qualified Wasm import name below.
extern "C" int32_t observe(int32_t value) {
  observedValue = value;
  ++observedCalls;
  return value + 100;
}

#ifdef __APPLE__
extern "C" int32_t observeSrf3(int32_t value) asm("_env::observe");
extern "C" int32_t observeSrf3(int32_t value) { return observe(value); }
#else
// Quote the ELF alias explicitly so GAS does not parse the colons as labels.
asm(".globl \"env::observe\"\n.set \"env::observe\", observe");
#endif

// Unlike the game scheduler, this harness can preset the count and observe
// each raw yield or completion without starting another invocation.
struct PlayerRun {
  using Entry = decltype(&fib_shim);

  PlayerRun(Entry entry, int32_t input, uint64_t budget, uint64_t count = 0)
      : input(input), context(stack.data(), stack.size(), budget, count) {
    start(&context.ctx, entry, &this->input, &output);
  }

  bool resume() { return swap(context.ctx.main, context.ctx.thread); }

  std::array<uint8_t, 8 * 1024> stack{};
  int32_t input;
  int32_t output = sentinel;
  CPPTowerRuntimeContext context;
};

TEST(Srf3IntegrationTests, FibYieldsAndResumes) {
  PlayerRun player(fib_shim, 16, 256);
  ASSERT_FALSE(player.resume());
  EXPECT_EQ(player.output, sentinel);
  ASSERT_TRUE(player.resume());
  EXPECT_EQ(player.output, 987);
}

TEST(Srf3IntegrationTests, ExhaustedCountYieldsAtEntry) {
  constexpr uint64_t budget = 256;
  // At UINT64_MAX, charging before the entry check would wrap to zero.
  for (uint64_t count : {budget, std::numeric_limits<uint64_t>::max()}) {
    SCOPED_TRACE(count);
    PlayerRun player(fib_shim, 0, budget, count);
    ASSERT_FALSE(player.resume());
    EXPECT_EQ(player.output, sentinel);
    ASSERT_TRUE(player.resume());
    EXPECT_EQ(player.output, 0);
  }
}

TEST(Srf3IntegrationTests, BothBranchPathsYieldAtBudgetFour) {
  // The fourth charged instruction is the first br_if. Including the return,
  // the two paths cost 9 and 30, so they yield 2 and 7 times respectively.
  for (int32_t n : {0, 1}) {
    SCOPED_TRACE(n);
    PlayerRun player(fib_shim, n, 4);
    int expectedYields = n == 0 ? 2 : 7;
    for (int i = 0; i < expectedYields; ++i) {
      ASSERT_FALSE(player.resume()) << "yield " << i;
      EXPECT_EQ(player.output, sentinel);
    }
    ASSERT_TRUE(player.resume());
    EXPECT_EQ(player.output, n);
  }
}

TEST(Srf3IntegrationTests, IncrementFitsBudgetExactly) {
  // local.get, i32.const, i32.add, and return fit in one tick.
  PlayerRun player(inc_shim, 41, 4);
  ASSERT_TRUE(player.resume());
  EXPECT_EQ(player.output, 42);
}

TEST(Srf3IntegrationTests, IncrementBudgetTwo) {
  PlayerRun player(inc_shim, 41, 2);
  ASSERT_FALSE(player.resume()); // local.get and i32.const
  EXPECT_EQ(player.output, sentinel);
  ASSERT_TRUE(player.resume()); // i32.add and the implicit return
  EXPECT_EQ(player.output, 42);
}

TEST(Srf3IntegrationTests, GuestCallsFinishOnLastUnit) {
  // The caller charges local.get, two calls, and return. Each increment
  // callee charges four instructions, including its return: twelve in total.
  PlayerRun player(calls_shim, 41, 12);
  ASSERT_TRUE(player.resume());
  EXPECT_EQ(player.output, 43);
}

TEST(Srf3IntegrationTests, GuestCallReturnPreservesCount) {
  // The first call returns at count six. Its caller must checkpoint that
  // returned count before executing the second call.
  PlayerRun player(calls_shim, 41, 6);
  ASSERT_FALSE(player.resume());
  EXPECT_EQ(player.output, sentinel);
  ASSERT_TRUE(player.resume());
  EXPECT_EQ(player.output, 43);
}

TEST(Srf3IntegrationTests, GuestCalleeResumePropagatesReset) {
  // Yield inside each callee. Their returned contexts must include both the
  // count reset after resumption and the subsequent charges.
  PlayerRun player(calls_shim, 41, 4);
  ASSERT_FALSE(player.resume()); // First callee: after i32.const.
  EXPECT_EQ(player.output, sentinel);
  ASSERT_FALSE(player.resume()); // Second callee: after local.get.
  EXPECT_EQ(player.output, sentinel);
  ASSERT_TRUE(player.resume());
  EXPECT_EQ(player.output, 43);
}

TEST(Srf3IntegrationTests, RecursiveCallsShareBudget) {
  // recurse(0) costs five; each outer activation adds ten. Input three costs
  // thirty-five. These budgets suspend on descent and unwinding, or finish
  // exactly on the final return. Every resume loop has a fixed bound.
  constexpr uint64_t cost = 35;
  for (uint64_t budget : {7u, 8u, 35u}) {
    SCOPED_TRACE(budget);
    PlayerRun player(recurse_shim, 3, budget);
    for (uint64_t i = 0; i < (cost - 1) / budget; ++i) {
      ASSERT_FALSE(player.resume()) << "yield " << i;
      EXPECT_EQ(player.output, sentinel);
    }
    ASSERT_TRUE(player.resume());
    EXPECT_EQ(player.output, 3);
  }
}

TEST(Srf3IntegrationTests, SelectAndHostImportConsumeBudget) {
  // The select is the fourth charge, the host call is the fifth, and the
  // return is the sixth. Only the return can finish the tick at the limit.
  constexpr uint64_t throughSelect = 4;
  constexpr uint64_t throughCall = 5;
  constexpr uint64_t throughReturn = 6;
  for (int32_t condition : {0, 1, -1}) {
    SCOPED_TRACE(condition);
    int32_t selected = condition == 0 ? 9 : 7;
    for (uint64_t budget : {throughSelect, throughCall, throughReturn}) {
      SCOPED_TRACE(budget);
      observedCalls = 0;
      observedValue = sentinel;
      PlayerRun player(tick_shim, condition, budget);
      if (budget != throughReturn) {
        ASSERT_FALSE(player.resume());
        EXPECT_EQ(player.output, sentinel);
        if (budget == throughSelect) {
          EXPECT_EQ(observedCalls, 0u);
          EXPECT_EQ(observedValue, sentinel);
        } else {
          EXPECT_EQ(observedCalls, 1u);
          EXPECT_EQ(observedValue, selected);
        }
      }
      ASSERT_TRUE(player.resume());
      EXPECT_EQ(observedCalls, 1u);
      EXPECT_EQ(observedValue, selected);
      EXPECT_EQ(player.output, selected + 100);
    }
  }
}
} // namespace
