// Keep both versions live so a context update must preserve its input value.
func.func @versions(%old: !tower_runtime.ctx) -> (!tower_runtime.ctx, !tower_runtime.ctx) {
  %next = tower_runtime.increment_count %old : !tower_runtime.ctx
  return %old, %next : !tower_runtime.ctx, !tower_runtime.ctx
}
