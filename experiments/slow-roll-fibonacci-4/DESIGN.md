# Scalar Fibonacci continuations

SRF4 explores explicit scalar continuations using the existing Fibonacci game.
Its pipeline and reusable overflow storage remain general over the verified
scalar CFG. The prototype's implementation and tests focus on Fibonacci;
entry selection does not restrict operations to the exact Fibonacci body.

## Logical execution

Preparation selects the entry before raising, so unused module memory and
global declarations do not become runtime storage. Raising uses temporary
memrefs for Wasm locals; pruning unreachable CFG blocks and promotion remove
those local slots. A promotion check reports any remaining `memref` operations
or values, without an allowed-operation list.
Entry selection, unreachable-block cleanup, upstream pass pipelines, and LLVM
export belong to the driver. The local-promotion check is the first new library
pass; promotion itself uses MLIR's existing `mem2reg` implementation.

The shared SRF3 instrumentation places one `charge` before each counted
instruction and `checkpoint` operations at budget-check locations. Structural
blocks, loops, local declarations, and structural returns are free. Charges
receive stable function-local identities before raising. Their computations
may disappear during promotion; their instruction boundaries remain.

Context is an SSA value. Shared threading has an opt-in preservation mode:
it retains the charge, inserts its count update after it, and leaves
checkpoints for continuation formation. SRF3 continues to lower markers into
its count/check-swap operations by default.
The actual signature supplies the guest ABI; no duplicate guest-type metadata
or context-preparation pass is needed.

Outlining closes each block or instruction group over all live inputs,
including values needed only by later successors. Edge operands determine
payload mappings. Helper CFG inside an instruction is grouped until the next
charge; administrative entry runs once, and helper cycles without a charge
are rejected. Point bodies are isolated and cannot capture outside SSA values.

The typed reference backend lowers points to ordinary functions. It provides
an inspectable intermediate execution path for small inputs, with inlining and
optional tail-call optimization disabled.

## Native payload and lifetime

A native transfer has one uniform signature: invocation pointer, point ID,
overflow pointer, two inline 32-bit words, and value context. Logical scalar
payloads contain i32 values or i1 predicates; context occupies no payload word.
All incoming overflow words are loaded before outgoing stores, preserving
parallel value permutations. The buffer is allocated once per invocation.

The dispatcher and point functions use exact matching LLVM signatures and
mandatory tail calls followed immediately by return. Start and Resume are
pointer-only wrappers; C++ never directly invokes the internal LLVM aggregate
calling convention.

A saved invocation contains its point, inline words, overflow, context, status,
and program identity. Resume requires suspended state and a valid runnable
point owned by the same program. It does not repeat entry initialization.
The generated program and context identity must remain alive across pauses.

## Fuel and mixed dispatch

Fine dispatch checks fuel before executing an instruction. Zero saves the
pending point unchanged; positive fuel decrements by one before guest work.
The return instruction owns its charge and completes without a trailing stop.
Metered Resume goes through dispatch; diagnostic stepping enters the saved
instruction directly and stops at its next transfer.

High blocks clone bounded chains of the already-grouped low bodies. Only the
designated forward edge becomes internal; backedges remain dispatch boundaries.
High and low variants use the same root payload layout. A high block is chosen
only when its whole cost fits; otherwise low execution advances one instruction.
Zero-fuel saves and administrative entry do not count as admitted high entries.

## Deliberate limits

The prototype does not implement guest memory/global storage, calls, heaps,
SIMD, or scheduling queues. Earlier scale and memory experiments remain
historical evidence, not current support claims. Keep small correctness checks
for the mechanisms exercised by Fibonacci; grow coverage when scope grows.
