# Actions

An `Action` is a named logical input (Jump, Fire, Move) with a typed value, a
level state that persists across frames, and edges that exist for one frame.
Gameplay reads actions; only the input system writes them.

## Identity

An action is identified by its key, never by its name. An action hydrated from
an input action asset carries the asset's key; an action created in code carries
a code key: `MakeCodeAction(owner, name, type)` (`CodeInput.h`) keys it under
its owner's path below the reserved `.code` mount, with the name as the leaf
(`AssetKey::FromCodePath`). A nil key is refused. Names are labels: several
actions may share one, and nothing looks an action up by name.

## Value and state

- **Value type**: `kBool`, `kAxis1D` or `kAxis2D`, fixed at construction.
- **Level state** (persists): `IsOngoing()`, `IsTriggered()`, `IsIdle()`,
  `GetValue()`.
- **Elapsed time**: `GetElapsedTime()`, how long the present activation has
  lasted, in real time. It can still be read in the frame in which it ends.
- **Edges** (current frame only): `WasStartedThisFrame()` (an activation began),
  `WasTriggeredThisFrame()`, `WasCompletedThisFrame()`,
  `WasCanceledThisFrame()`, `WasReleasedThisFrame()` (Ongoing → Idle),
  `WasValueUpdatedThisFrame()`, and the full `GetFrameTransitions()` list.
- **Configuration**: `SetConsumesInput()` (see
  [mappings.md](mappings.md#consumption)) and `SetAccumulation()`.

The state mutators are private. `InputSystem` and `InputActionMapping` write
actions; unit tests use the `testing::ActionTestAccess` peer
(`Test/ActionTestAccess.h`). Gameplay cannot desynchronize an action from its
bindings.

## Several bindings, one action

Each `InputActionMapping` that drives an action records its own latest
evaluation (a _contribution_: state, value and the frame it was written in).
After every contribution the action recombines all of them:

| Field     | Rule                                                                                                                                                                  |
| --------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Ongoing   | Any contribution is ongoing.                                                                                                                                          |
| Triggered | Any contribution triggered **in the current frame**. Older contributions keep their ongoing bit but not their edges.                                                  |
| Canceled  | Some contribution canceled in the current frame **and** the combined action is not active. A cancel from one binding does not cancel an action another binding holds. |
| Value     | Combined per component by the accumulation mode. `kBool`: any true. A contribution's value counts while its binding is triggered or ongoing, and is zero otherwise.   |

Accumulation modes (`ActionAccumulation`):

- `kHighestAbsolute` (default) — per component, keep the value with the largest
  magnitude. W and Up Arrow both bound to forward give 1, not 2; W + D give (1,
  1).
- `kCumulative` — sum per component. W + S give 0 (opposing keys cancel); W and
  Up Arrow give 2, which is the documented trade-off.

This matches Unreal Enhanced Input's per-mapping aggregation and its
highest-absolute default (`EInputActionAccumulationBehavior`).

When a binding goes away (its context is deactivated or removed), its
contribution is removed and the action recombines.

## Relative values

Mouse motion and wheel bindings are relative: their value is the sum of every
event received in the current frame, and returns to zero in the next frame
without motion. `GetValue()` of a look action is therefore the whole-frame
delta, independent of how many events the device sent or the frame rate.

### Only accepted input counts

A binding contributes its value only while its triggers accept the input, that
is while the binding is triggered or ongoing:

- A relative binding reports the motion its triggers accepted in the current
  frame. Motion they reject is dropped, not deferred.
- An absolute binding (a key, a button, a stick) contributes zero while it is
  neither triggered nor ongoing.

So gated input never leaks into the value. A camera look bound to `MouseXY` with
an implicit Chain on a right-button action (see
[Chain](Triggers/chain.md#implicit-gate-chord)) reads (0, 0) while the button is
up, the frame's mouse delta while it is held, and (0, 0) again once it is
released, so gameplay can read `GetValue()` without checking the state. This
matches Enhanced Input, which resets an action's value when its trigger state is
None. Do not sum `GetFrameTransitions()` values to recover a delta; transitions
record state changes, not samples.

## Activation outcome: Completed or Canceled

An _activation_ starts when the action becomes active (triggered or ongoing) and
ends when it becomes inactive. It ends with exactly one closing edge:

- **Completed** if it triggered at least once and was not canceled.
- **Canceled** if it never triggered, or if it was interrupted.

It starts with one edge too, whichever trigger begins it: a long hold starts
when the key goes down, and triggers later.

Activations that trigger without holding (Pressed, Released, Tap, and a
one-frame Pulse) complete at the start of the following frame, so gameplay sees
Triggered in frame N and Completed in frame N+1.

| Scenario                                              | Edges                                |
| ----------------------------------------------------- | ------------------------------------ |
| Hold E 0.5 s to open a door, release after it opened  | Triggered ... Completed              |
| Release E at 0.2 s of a 0.5 s hold                    | Canceled                             |
| Auto-fire Pulse, release between pulses after 3 shots | Triggered ×3, Completed              |
| Jump (Pressed)                                        | Triggered, then Completed next frame |
| Sprint held while its context is deactivated          | Canceled                             |

Unreal derives Completed from the trigger state at the moment of release, so it
reports Canceled for a Pulse released between pulses even after it fired. Oxygen
decides by outcome: the auto-fire succeeded, so it completes. Unreal's invariant
— every triggered activation completes — is kept.

## Ticks

The edges of a frame are the wrong tool for the rules of a game: a frame may
have no tick (the edge is lost) or several (the edge is seen twice). So each
tick has an [input snapshot](input-snapshot.md) of its own, with all that has
happened since the tick before:

```cpp
// In a phase of the tick:
const auto input = std::static_pointer_cast<const input::InputSnapshot>(
  context->GetInputSnapshot());
if (input->DidActionTrigger(jump)) {
  body.ApplyJumpImpulse();
}
```

One press is seen by exactly one tick. Two presses in the time of one tick are
seen as one; `GetActionTransitions` has both. While nothing happens, ticks share
one snapshot.

## Frame lifecycle

```mermaid
flowchart TD
  A["kFrameStart: begin frame<br/>clear edges and transitions<br/>complete non-held activations"]
  A --> B["kInput: contributions from mappings<br/>recombine, record transitions"]
  B --> C["end of kInput: snapshot copied<br/>edges stay readable until the next frame"]
  C --> A
```

Edges and transitions are readable on the action from the end of `kInput` until
the next `kFrameStart`. Readers outside that window (parallel tasks, frames in
flight) use the `InputSnapshot`.

## Usage

```cpp
if (fire->WasTriggeredThisFrame()) { weapon.Fire(); }
if (aim->IsOngoing()) { camera.Aim(); }
if (open_door->WasCompletedThisFrame()) { anim.EndInteraction(); }
if (open_door->WasCanceledThisFrame()) { anim.AbortInteraction(); }
const auto look = look_action->GetValue().GetAs<oxygen::Axis2D>();
camera.AddYawPitch(look.x, look.y);
```
