// Transitive liveness closes branch-only blocks; this is OutlineCPS.cpp's example.
// RUN: jit-calc-opt %s --srf4-outline-cps > %t.actual
// RUN: jit-calc-opt %S/forward.expected > %t.expected
// RUN: diff %t.expected %t.actual
// RUN: jit-calc-opt %t.actual > %t.roundtrip
// RUN: diff %t.actual %t.roundtrip

func.func @forward(%x: i32) -> i32 {
  cf.br ^middle
^middle:
  cf.br ^last
^last:
  return %x : i32
}
