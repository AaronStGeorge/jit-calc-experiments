# Wiki log

## [2026-11-21] setup | Initialize wiki

Started the wiki on `vibesperimentation` with an index, a log, and maintenance instructions in `AGENTS.md`.

## [2026-11-21] ingest | Fabric agent discovery

Added the [Fabric discovery guide](fabric-agent-discovery.md) and its [test record](sources/fabric-discovery-test.md). The retry worked; the cause of the earlier discovery failure remains unknown.

## [2026-11-21] verify | List all visible Fabric agents

Verified that `discover_agents` with `{}` on the installed MCP server and `npx @synadia-ai/agent-fabric agents` both returned the same three Pi agents. Updated the guide to explain unfiltered discovery first, then how to target one address.

## [2026-11-21] lint | Add a context-aware discovery fallback

Agent 1 confirmed that the guide worked for messaging a single agent. Its tool interface didn't submit `{}`, and the CLI failed because the required environment variables weren't set. Added a CLI recipe for an active Fabric-managed NATS context and instructions for obtaining authorized caller credentials when no context is available.

Agent 3 independently ran the new fallback as written, listed all three agents, and got a reply from agent 1. Its tool interface also couldn't submit `{}`. Clarified that the CLI prints the server URL and that an exact lookup after CLI listing supplies the target's signing requirement and instance count.

## [2026-11-21] verify | Pin LLVM and build on Apple Silicon

Added the [LLVM build guide](llvm-build.md) and its verification record. Verified the exact LLVM revision, fixed a mixed-SDK CMake cache, and passed the default build and all five tests on macOS ARM64. The Linux x86 worker started an LLVM build at the same revision and reproduced the existing AArch64 assembly blocker; Linux build and test results are pending.

## [2026-11-21] ingest | Vendor LLVM and raylib

Updated the [LLVM build guide](llvm-build.md) with the pinned submodules and IREE-style in-tree CMake setup. Recorded the upstream IREE snapshot, successful Ninja graph generation and vendored smoke build, and pending full-build verification in the verification record.

## [2026-11-21] verify | Keep the LLVM sub-build minimal

Removed Clang, LLD, and the WebAssembly backend from the vendored LLVM build. Verified that the Ninja plan excludes Clang and LLD and that the separately supplied Clang produces a WebAssembly fixture. Restarted the macOS build with MLIR and the host backend only.

## [2026-11-21] verify | Pass the minimal vendored build on Apple Silicon

The incremental Release build completed in `build/vendored`, and `check-jit-calc-experiments` passed all five tests without building Clang or LLD from source. Recorded the result in the [build guide](llvm-build.md) and the supporting logs in the verification record.

## [2026-11-21] verify | Run README smoke checks

Verified the Python Fibonacci pipeline and individual lit command against `build/vendored`, fixed their setup instructions, and documented the LLVM Wasm importer's Fibonacci fixture limitation. Recorded the observed results, including the CLI and GUI startup checks.

## [2026-11-21] verify | Audit removal of standalone LLVM

Repaired the local LLVM submodule's dangling Git alternate, reran the vendored smoke checks without the removed checkout, and started a clean build. Recorded the remaining legacy cache and shell references in the verification record.

## [2026-11-21] verify | Complete the standalone LLVM removal check

The from-scratch build in `build/standalone-free` completed all 4,527 Ninja steps, and `check-jit-calc-experiments` passed all five tests (exit status `0`). Recorded the result and log paths in the verification record.

## [2026-11-25] lint | Remove retired documentation links

Removed the root README and LLVM build verification record, and cleaned up links to them.

## [2026-11-25] verify | Separate coroutine backends and rebase PR #2

Recorded the [architecture options and cross-platform results](llvm-build.md#coroutine-builds-on-arm64-and-x86_64) for PR #2. Rebased onto `vibesperimentation` without restoring the retired documentation, and recorded the default base branch in `AGENTS.md`.

## [2026-11-25] update | Select coroutine assembly automatically

Removed the redundant `JIT_CALC_ARCH` config option. CMake selects the assembly from its target architecture.

## [2026-11-25] update | Make x86_64 coroutine backends Linux-only

Removed the Mach-O symbol handling from both x86_64 backends. CMake rejects x86_64 macOS targets; macOS builds use ARM64.

## [2026-11-25] update | Build TowerRuntime as one static library

Renamed the static target to `TowerRuntime` and removed the unused shared target and its lit substitution. The demos and integration tests link the static library.

## [2026-11-26] verify | Update LLVM to upstream main snapshot

Pinned LLVM/MLIR to upstream `6e144d9` and removed the LLVM C++17 override. Recorded the [native macOS ARM64 and Linux x86_64 verification](sources/llvm-6e144d9-verification.md) and the Linux module-scanner workaround.

## [2026-12-06] ingest | Record preferred pass-comment style

Added the [pass-comment guide](pass-comments.md) and separate [source evidence](sources/pass-comment-style.md) from the user instructions and SRF4 handoff. Comments should explain behavior and invariants beside the implementation, use small before/after MLIR examples, and be checked against actual pass execution. This wiki update records only the comment-style preference.

## [2026-12-05] design | Define scalar SRF4 hybrid continuations

Added the [SRF4 design](../experiments/slow-roll-fibonacci-4/DESIGN.md) and experiment entry page. The user confirmed SRF4 is distinct from SRF3, may reuse useful shared passes, and should use a hybrid continuation with a single reusable overflow buffer. Documented compiled high/low blocks, a generated scalar dispatcher, inline arguments, overflow ownership and safe in-place updates, save/resume, lowering stages, and validation. SIMD and queues remain future work. Added the [separate evidence record](sources/srf4-design-evidence.md) for source inspection, observed Fibonacci costs, and ARM64 native transfer probes. This update adds documentation only; it does not implement or validate an SRF4 runtime. Existing wiki and LLVM working changes were preserved.

## [2026-12-06] plan | Break SRF4 into reviewable compiler stages

Added the [SRF4 implementation plan](../experiments/slow-roll-fibonacci-4/PLAN.md) with eight pieces, proposed pass contracts, before/after IR, and tests at each boundary. The user retained `uint32_t *` overflow storage. Low-only native execution precedes high-block composition. Verified that existing `mem2reg` removes selected-function local memory in increment and Fibonacci while preserving charges and checkpoints; recorded the [source evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#local-promotion-check-for-the-implementation-plan). Documented increment outputs matched actual pass results, and the illustrative hybrid LLVM output compiled to ARM64. New SRF4 passes remain proposals. Updated the experiment links, design pipeline detail, and wiki index; no SRF3 implementation or checkout changes were made by this documentation task.

## [2026-12-07] verify | Compile C stack objects across Wasm blocks

Recorded five optimized C-to-Wasm probes in the [SRF4 evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#c-stack-objects-across-wasm-control-flow), including arrays mutated across branches and loops, an opaque helper, and dynamic allocation. The subagent compiled and executed the examples; the primary agent reviewed the C/WAT and independently repeated 7,680 result and stack-pointer checks plus three live-memory callbacks. Clarified the [design's native stack lifetime rule](https://github.com/AaronStGeorge/jit-calc-experiments/blob/190161f685b37b09ba079fa3afc4fc206f384a10/experiments/slow-roll-fibonacci-4/DESIGN.md#native-stack-lifetime-and-guest-memory): live addresses and persistent guest memory survive block transfers, including leaf red-zone storage. Guest memory remains outside initial SRF4; no SRF4 suspension or SIMD behavior was tested.

## [2026-12-08] plan | Start SRF4 with unmetered CPS outlining

Reordered the [SRF4 implementation plan](../experiments/slow-roll-fibonacci-4/PLAN.md) around the user's compiler-first sequence: basic-block CPS outlining, then original-instruction outlining using the same pass, before context, hybrid layout, native dispatch, or fuel. Updated the design, README, and index. Added a proposed CPS-to-CFG execution route for early semantic tests and made source-boundary preservation an explicit later front-end requirement. Recorded [actual unmetered raising, promotion, and context-threading checks](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#unmetered-front-end-for-cps-outlining); documented standard-IR examples match shared-pass output. New CPS passes remain proposals; no source implementation or branch changes were made.

## [2026-12-08] plan | Specify the first executable CPS outlining slice

Created the focused [CPS outlining document](../experiments/slow-roll-fibonacci-4/CPS-OUTLINING.md) for preparation and basic-block outlining. It specifies blocks-to-functions, yields-to-calls, eventual guest results returned through each call, and a three-way execution comparison with a staged Wasm corpus. Updated the broader plan/design to use that test route and documented its ordinary-call stack limit. Recorded [macOS ARM64 backend specimen checks](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#function-and-call-execution-for-the-first-cps-slice): 108 diamond cases and 50 handwritten Fibonacci call-chain cases passed, with Fibonacci also compared to the original Wasm in Node. New CPS passes remain unimplemented; no claim is made that raising plus promotion supports all Wasm.

## [2026-12-08] implement and verify | Execute and stress-test SRF4 CPS outlining

Implemented the focused preparation/basic-block slice on `srf4/cps-outlining`
from `vibesperimentation` at `920ed2e`, using five collaborating full threads.
Added the distinct SRF4 driver, preparation/outlining/function-materialization
passes, typed TowerRuntime CPS operations, and structural and differential
tests. Updated the [running instructions](../experiments/slow-roll-fibonacci-4/README.md),
focused document's actual checked IR examples, broader design status, and index.
The [separate validation evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#implemented-cps-slice-and-broad-wasm-validation)
records 82 supported entries/programs and 1,733 input vectors agreeing across
Node Wasm, direct native CFG, and CPS native functions; 28 unsupported cases
produced their expected stage-specific diagnostics.

The full build and project suite passed (50/50), as did the focused shared
MLIR suites (111/111), on macOS ARM64. Recorded five local shared Wasm fixes
and the demonstrated need to prune unreachable CFG blocks before promotion.
No fundamental CPS/promotion blocker was found in the tested subset; actual
guest memory and other unsupported semantics remain explicit boundaries.
Fuel, instruction-sized blocks, hybrid save/resume, dispatch, and SIMD remain
future work. Preserved prior wiki/design content and the user-owned ObjectYAML
edits; changes are local and uncommitted.

## [2026-12-08] implement and verify | Execute guest stack and heap storage through CPS

Extended the focused SRF4 slice with shared Wasm scalar loads/stores,
`memory.size`, `global.set`, `drop`, and `br_table` import support; fixed-memory
raising now uses page-sized zeroed storage and explicit bounds checks. SRF4
binds instance-owned memory/globals to borrowed parameters and carries those
references through CPS transfers. Added repeated/interleaved instance scenarios,
byte/global snapshots, and precise native bounds-trap checks. Updated the
[running instructions](../experiments/slow-roll-fibonacci-4/README.md),
design/plan, executed before/after state-binding example, and index.

The [separate evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#guest-stack-and-heap-execution)
records 40 stack/heap entries and 417 calls, including 50 expected traps and
295 snapshots, matching Node, direct native CFG, and CPS execution. Optimized
heap fixtures exposed the missing `br_table` opcode; implementing it made both
pass. All nine previously blocked C stack fixtures now execute. The full
inventory is 62 fixed entries/791 inputs, 40 memory entries/417 calls, and
33 generated programs/1,056 inputs, with 15 expected unsupported boundaries.

The full build, project tests (59/59), and focused shared-MLIR tests (133/133)
passed on macOS ARM64. Updated SRF3's obsolete memory-constructor expectation;
its runtime tests pass. Local allocations disappear after promotion while
guest-memory operations intentionally remain. No fundamental CPS/promotion
blocker appeared in the tested subset. Fuel, instruction-sized blocks,
save/resume, dispatch, and SIMD remain future work; Linux execution and native
post-trap memory observation remain unverified. Preserved historical evidence
and the preexisting ObjectYAML edits; work is local and uncommitted.

## [2026-12-08] review and simplify | Independently audit the CPS implementation

Five teammates cross-reviewed code written by other authors. Consolidated
branch-target and JSON invocation parsing, replaced manual CPS construction
with generated typed builders, removed redundant checks/cleanup and unused
test-tool wiring, and retained all existing fixtures. Implementation shrank
by 68 lines relative to the archived pre-review snapshot. Added focused
regressions for surplus operands at implicit function return and malformed
prepared signature metadata. The corpus runner now snapshots input binaries
before Node and native execution; an end-to-end regression verifies that
deleting temporary originals cannot change the tested bytes.

The [review evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#independent-review-and-simplification)
records independent findings, before/after malformed-binary results, identical
typed-builder IR, and unchanged execution-corpus results. Full build,
60/60 project tests, and 134/134 shared-MLIR tests passed on macOS ARM64.
No fundamental defect in the tested CPS/memory model appeared. Full Wasm
validation and the future fuel/suspension/SIMD runtime remain outside that
conclusion. Prior ObjectYAML changes remain byte-identical; no commits or
pushes were made.

## [2026-12-08] plan | Deliver SRF4 as eight tested commits

Added the [delivery stack](../experiments/slow-roll-fibonacci-4/DELIVERY.md):
the current CPS baseline followed by instruction outlining, context, hybrid
dispatch, save/resume, fine-only fuel, mixed high/low execution, and game/target
validation. Each slice requires an independent simplification review, formatting,
a full incremental build, and focused semantic tests before commit. The plan
reuses the existing corpus and keeps new tests compact. SIMD remains out of scope.

## [2026-12-08] implement and verify | Outline original Wasm instruction groups

Added an optional decoder callback and SRF4 markers that survive raising and
promotion, including erased local operations and a distinct synthetic return.
The same outliner now groups each instruction with its internal helper CFG;
setup remains an initial-only administrative entry. The function backend clones
whole regions and rewrites only external transfers. Added optional native traces
and compact source/IR tests without expanding the generated corpus.

Independent review and actual execution passed for the supported fixed and
stack/heap corpora in instruction mode, including the existing 200-value case.
The [evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#instruction-sized-cps-validation)
records exact counts, trace checks, malformed-IR diagnostics, and unchanged
basic-mode output. Updated the design/plan and running instructions; context,
hybrid dispatch, and fuel remain later slices.

## [2026-12-08] implement and verify | Thread explicit SRF4 context

Reused the shared context-threading pass before CPS outlining and added an
experiment-local immutable instance-pointer/count representation. Optional
instruction-entry observations survive branches, loops, and returned context;
persistent instances retain independent counts and memory. Existing memory
references remain explicit arguments. Compact tests reuse Wasm fixtures and
check old/new SSA context values, context-last signatures, and instance state.
The [evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#explicit-context-validation) records
independent review, executed comment examples, and native comparisons. No fuel
or suspension policy was introduced.

## [2026-12-08] implement and verify | Execute hybrid native dispatch

Added deterministic two-word/overflow layouts, instance-buffer provenance, and
a uniform mandatory-tail-call dispatcher with compiled descriptors. The host
allocates overflow once per invocation and uses a pointer-only Start ABI.
The typed backend remains available. Compact native tests cover overlapping
wide/narrow layouts, allocation counts, and million-iteration loops; one
execution-only sweep reused existing Node/binary evidence for all fixed and
memory cases. The [validation record](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#hybrid-native-dispatch-validation)
distinguishes macOS execution from Linux code generation. Independent review
and executed pass-comment examples passed. Suspension and fuel remain next.

## [2026-12-08] implement and verify | Save and resume SRF4 continuations

Added explicit saved invocation state, pointer-only Resume, and an owning host
helper while keeping the uniform native transfer ABI. Instruction stepping
returns to the host before each source instruction and captures only active
payload words plus requested guest-state snapshots. Compact tests reuse existing
fixtures for wide permutations, interleaved stack/heap executions, input
lifetime, and lifecycle rejection. The [evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#saveresume-validation)
records independent review and native checks. Fuel and high/low selection remain
separate steps.

## [2026-12-08] implement and verify | Meter source instructions with exact fuel

Added fine-only native admission/debit using the existing saved continuation
and transfer ABI. Explicit per-tick budgets replace remaining fuel; zero budget
preserves the pending instruction, and return on the last unit completes.
Compact tests reuse stepping snapshots, wide stack/heap interleaving, and a small
SRF3 policy overlap probe. The [evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#fine-only-fuel-validation)
records independent review, exact tick outcomes, and trap admission checks.
High/low selection remains separate.

## [2026-12-08] implement and verify | Select affordable high or low blocks

Added bounded high plans over existing instruction bodies, canonical payload
layouts, and native affordability selection. Memory/assert instructions stay
low-only. Optional high-entry statistics establish actual selection without
adding counter work to normal code. Paired schedules and the existing wide
stack/heap interleaving harness agree at every saved boundary. The
[evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#mixed-highlow-validation) records
independent review, plan verification, and emitted-code checks.

## [2026-12-08] implement and verify | Complete the game and target checks

Added the 20-tick game using the existing continuation runtime, with retained
inputs, same-tick publication, later-tick restart, and separate setup/execution
timing. Compact source-cost and SRF3 comparisons reuse the existing fixture.
Native Linux checks cover both supported architectures with exact-head/pin
verification and preserved logs. The
[evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#game-and-supported-target-validation)
separates local execution, reviewed CI setup, and actual target-run results.
Updated SRF4 index descriptions and aligned the documented pass order.


## [2026-12-08] simplify | Keep experimental checks focused

Removed the GitHub Actions workflow and dedicated Linux script. Reduced the
corpus, generated artifacts, duplicate native matrices, and test-reporting
scaffolding while retaining distinct compiler/runtime contracts. The
[evidence](https://github.com/AaronStGeorge/jit-calc-experiments/blob/b1256fafc92285ebfb835e34754f86a857240ba9/wiki/sources/srf4-design-evidence.md#experimental-test-simplification)
keeps prior Linux results associated with their original head. The eight-PR
history is reconstructed and each commit validated independently.

## 2026-12-08: SRF4 narrowed to the Fibonacci prototype

Removed guest-memory/global capabilities, scenario/snapshot handling, broad
Wasm fixtures, and scalability acceptance tests. Reused SRF3 charge/checkpoint
instrumentation on the unchanged base LLVM pin. Kept the scalar CPS pipeline,
context, native inline/overflow storage, save/resume, fuel, and mixed dispatch.
The narrowed draft passed a full macOS ARM64 build and 72 retained project tests.
The eleven published pieces record their own independent gates in their PRs.
Archived earlier scale/platform evidence by immutable revision links; those
Linux runs are not validation claims for the rewritten commits.

## 2026-12-09: SRF4 pass placement and simpler preparation

Moved the compiler passes into the existing TowerRuntime transform and LLVM
conversion libraries, retaining the experiment's driver and host lifecycle.
Removed duplicate guest-signature metadata and the literal Fibonacci opcode
whitelist; lowering and prepared-IR validation determine supported operations. Removed unused math conversion
support. Updated the [source evidence](sources/srf4-design-evidence.md) and
[experiment README](../experiments/slow-roll-fibonacci-4/README.md).

## 2026-12-09: SRF4 driver-owned preparation

Narrowed the first PR to the prepared-CFG verifier plus the experimental driver.
The driver owns entry selection, unreachable-block cleanup, standard pass
pipelines, LLVM export, and JIT setup. Removed the selection/pruning pass
wrappers, their fixtures, the handwritten section scanner, and the extra
standalone headers. Actual CPS/context conversion passes arrive with their
features. Updated the [delivery description](../experiments/slow-roll-fibonacci-4/DELIVERY.md)
and [source evidence](sources/srf4-design-evidence.md).

## 2026-12-09: Keep only the local-promotion check

Narrowed the first SRF4 check to residual memref operations and values. Removed
the operation/type whitelist and other CFG/signature restrictions from that
pass, renamed it VerifyPromotedLocals, and retained the driver-owned pipeline.
The small test set checks remaining local storage and acceptance of memory-free
IR outside the former list. Updated the [pipeline](../experiments/slow-roll-fibonacci-4/PLAN.md)
and [source evidence](sources/srf4-design-evidence.md).
