# Preparing and outlining Fibonacci

The direct path selects the exported scalar function, raises Wasm to standard
MLIR, prunes unreachable blocks, and promotes local slots. The promotion check
reports remaining `memref` operations or values; it has no operation whitelist.

CPS points declare ordered live inputs. An implementation owns an isolated
region; `yield`, `cond_yield`, and `finish` describe transfer and completion.
The automatic outliner computes a fixed point of successor requirements,
translates block arguments through each edge, and sorts payloads by stable SSA
order. Context, when present, is last.

For example, a value used only after a forwarding block remains live:

```mlir
func.func @forward(%x: i32) -> i32 {
  cf.br ^middle
^middle:
  cf.br ^exit
^exit:
  return %x : i32
}
```

The middle and exit continuations both receive `%x`. The typed lowering turns
those transfers into calls with the same ordered payload; the native lowering
later assigns physical words without changing the logical mapping.

With shared charges present, formation splits before charges and separates
the administrative entry. Each instruction group includes its marker-free
helpers until the next charged instruction. Checkpoints are uncharged and do
not create extra instruction points. The same liveness/outlining algorithm
then closes those groups over their inputs.

Focused tests cover forwarding, branch/loop mappings, one malformed payload,
context ordering, and grouping. [The native design](DESIGN.md) describes
physical transfers and suspension; [the README](README.md) contains commands.
