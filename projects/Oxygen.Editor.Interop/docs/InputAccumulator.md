# InputAccumulator (host-side)

Purpose

- Host-agnostic component to coalesce high-frequency raw input into one logical
  update per engine frame.

Principles

- Per-viewport accumulators (mouse/scroll are summed; key/button events
  preserved in order).
- Thread-safe: host/UI thread(s) push; host frame-start drains on
  engine/dispatch thread.
- Focus-loss discards accumulated deltas but preserves ordered state
  transitions.

Why the host does this: a hosted engine does not read the queue of the operating
system, so nothing else limits the flow. A mouse can send a hundred moves in one
frame. Summed, they give the same result and one update for each frame; sent one
by one, they fill the engine's channel. Keys and buttons are never merged,
because a press and its release in one frame are two facts.

Public API

- `void PushMouseDelta(ViewId, Vector2f)`
- `void PushScroll(ViewId, float)`
- `void PushKeyEvent(ViewId, KeyEvent)`
- `void PushButtonEvent(ViewId, ButtonEvent)`
- `AccumulatedInput Drain(ViewId)`
- `void OnFocusLost(ViewId)`

Integration

- Create an `InputAccumulator` in the interop/host layer.
- In the host frame-start hook: call `Drain(view)` for the relevant `ViewId`s
  and forward the resulting events to the engine writer
  (`InputEvents::ForWrite()`).
- Use `InputAccumulatorAdapter` with an implementation of `IInputWriter` that
  wraps the engine writer.

Testing

- Unit tests should validate accumulation, ordering, focus-loss semantics, and
  multi-view isolation. Implement a direct-injection harness that spawns a
  writer thread to push events rapidly and a test thread to `Drain()` once.
