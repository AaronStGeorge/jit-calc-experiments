# Comments in compiler passes

Explain what the pass does and why its transformations preserve the intended
behavior. Put comments beside the implementation they explain, beginning the
file with a brief purpose comment. Describe important input assumptions,
invariants, operation ordering, and unsupported cases when they help a reader
understand the code. Avoid narrating each C++ statement or focusing comments on
where the implementation came from.

Use small before/after MLIR examples to make transformations concrete. Show the
operands, results, types, and operation placement that matter to the explanation.
Distinguish complete examples from excerpts requiring surrounding IR.

Check examples against the actual pass: run the before input, parse the expected
after input, and compare their canonical output. Exercise relevant rejection or
preservation behavior as well. A plausible-looking snippet or a successful parse
alone does not establish that the comment matches the implementation.

The comments in
[`RaiseMeteredWasm.cpp` at PR #7's reviewed revision](https://github.com/AaronStGeorge/jit-calc-experiments/blob/84d2cadd48f4b3cd171b31a3ddf7bba61ca7c9fd/lib/Conversion/WasmSSAToTowerRuntime/RaiseMeteredWasm.cpp)
illustrate this style: marker preservation, local-reference materialization, and
qualified import names each have a behavioral explanation and before/after IR.

Source: [user preference and SRF4 handoff](sources/pass-comment-style.md).
