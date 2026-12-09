# Explicit scalar CPS

Points declare ordered inputs; isolated bodies finish or transfer those values.
Typed lowering clones the bodies into ordinary functions and rewrites transfers
to calls. The reference path uses bounded Fibonacci inputs.

Automatic outlining computes successor requirements to a fixed point, translates
block arguments along each edge, and keeps stable SSA payload order. A value
used only after a forwarding block must pass through that block too.

Context is a value passed last in each payload and returned with the result.

Fine grouping splits at shared charges, includes marker-free helpers, and uses
the same liveness analysis. Checkpoints add no instruction or point cost.
