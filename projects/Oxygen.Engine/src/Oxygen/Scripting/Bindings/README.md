# Script bindings

How the functions of the [script API](../Api/README.md) get into Luau: which
parts there are, what they promise, and what somebody has to know who writes a
binding by hand. It is for those who work on the scripting module.

**To add or change something that scripts can use, read
[the script API](../Api/README.md) instead.** There, a function is a declaration
in C++, and everything on this page is done for it. Why it is made like this
says the [design](../../../../design/scripting/script-api-generation.md).

Some areas do not work like this yet: what a node shows, its script slots, the
environment, physics, content and input. They are the files
`../Api/*/*Bindings.cpp`. For them, the
[second half](#areas-that-are-written-by-hand) of this page holds, until
[they have moved](../../../../plan/script-api-migration.md). Do not write a new
area in this way.

- [How it works](#how-it-works): [parts](#parts) · [packs](#packs) ·
  [registration](#registration) · [closed tables](#closed-tables) ·
  [handles](#handles) · [context](#context) ·
  [definitions](#descriptions-and-definitions)
- [Areas that are written by hand](#areas-that-are-written-by-hand):
  [names](#names) · [table or userdata](#table-or-userdata) ·
  [no leaks](#no-leaks) · [registering](#registering) ·
  [errors and the stack](#errors-and-the-stack) · [phases](#phases) ·
  [changing a binding](#changing-a-binding) · [where to look](#where-to-look) ·
  [common mistakes](#common-mistakes)

## How it works

### Parts

| Part                                     | What it does                                                                               |
| ---------------------------------------- | ------------------------------------------------------------------------------------------ |
| [`../Api`](../Api/README.md)             | What scripts get, one folder for each pack                                                 |
| [`Vocabulary`](Vocabulary)               | The types that a declaration uses, such as `Changing` and `WhileThere`. It knows no Luau   |
| [`Bridge`](Bridge)                       | Calls a C++ function from Luau: values, mistakes, phases and handles. It knows no function |
| [`BindingRegistry`](BindingRegistry.h)   | Puts the namespaces of a pack into the table `oxygen`                                      |
| [`LuauDefinitions`](LuauDefinitions.h)   | Lists the packs, and writes their definitions                                              |
| [`EventRuntime`](EventRuntime.h)         | Who listens to what, and the present phase                                                 |
| [`ScriptPhase`](ScriptPhase.h)           | What scripts call the phases                                                               |
| [`ScriptTables`](ScriptTables.h)         | Which tables `oxygen.script` has made                                                      |
| [`LuaBindingCommon`](LuaBindingCommon.h) | The context, and the tags of userdata                                                      |
| [`BindingTable`](BindingTable.h)         | Registers a table of functions that are written by hand                                    |
| [`ApiSearch`](ApiSearch.h)               | Finds a name or a description, for the command `scripting.api`                             |

### Packs

A **pack** implements
[`contracts::IScriptBindingPack`](Contracts/IScriptBindingPack.h) and registers
one or more **namespaces** under the table `oxygen`.

| Pack      | In a script                                                                                                                                                    | How it is written                                                                     |
| --------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| `Core`    | `oxygen.app`, `oxygen.conventions`, `oxygen.events`, `oxygen.hash`, `oxygen.log`, `oxygen.math`, `oxygen.param`, `oxygen.script`, `oxygen.time`, `oxygen.uuid` | Declared                                                                              |
| `Scene`   | `oxygen.scene`, and the nodes with their lights and cameras                                                                                                    | Declared. What a node shows, its script slots and the environment are written by hand |
| `Content` | `oxygen.assets`                                                                                                                                                | By hand                                                                               |
| `Input`   | `oxygen.input`                                                                                                                                                 | By hand                                                                               |
| `Physics` | `oxygen.physics`, with a table for each kind of thing                                                                                                          | By hand                                                                               |

### Registration

When it is attached to the engine, `ScriptingModule` makes the environment of
the scripts, calls the `Register` method of every pack, and closes the table
`oxygen`. After that, `RegisterBindingPack` answers `false`: a pack that comes
later is not taken.

```text
ScriptingModule
  ├─ for each IScriptBindingPack:
  │    pack.Register({ lua_state, runtime_env_ref })
  │      └─ RegisterBindingNamespaces(state, runtime_env_ref, namespaces)
  │           ├─ ensure runtime env table  (via runtime_env_ref)
  │           ├─ ensure oxygen{}           (create if absent)
  │           ├─ ensure oxygen.__namespaces{}
  │           ├─ for each BindingNamespace:
  │           │    descriptor.register_fn(state, oxygen_table_index)
  │           └─ mark oxygen.__namespaces[name] = true
  └─ CloseTables(state, oxygen)
```

`BindingNamespace` (in `Contracts/BindingDescription.h`) is
`{ name, register_fn, describe }`. `name` is recorded in `oxygen.__namespaces`
for runtime introspection; `describe` returns the Luau types of everything
`register_fn` adds ([definitions](#descriptions-and-definitions)). A pack lists
its namespaces through `IScriptBindingPack::Namespaces()`, which both
registration and the generated definitions read.

### Closed tables

`CloseTables` makes `oxygen` and all tables in it read-only. A name that a table
does not have is a mistake from then on, and not `nil`: the script stops, and is
told which name may be meant. So a misspelled function is found in the line
where it stands, and not where the `nil` is called.

A script cannot get around this. `getmetatable` gives it `false` for these
tables and for its own environment.

### Handles

A **handle** is userdata that stands for something of C++, such as a node. The
bridge makes it out of the `Handle` of its type: its metatable, its members, and
how it is compared and written as text.

**One thing has one handle**, when its `Handle` has a `PushIdentity`. The bridge
keeps the handles that scripts hold in a weak table, under this identity. So a
node can be the key of a table, whoever has given it to the script. A handle
whose thing is gone is not handed out again, even if a new thing has the same
identity.

### Context

There are three distinct context objects, each with a different lifetime and
storage strategy.

#### Runtime context: in the registry, for a frame

`LuaRuntimeContext` is stored as tagged userdata in the Lua registry under an
address, not a text, since most calls look for it (tag: `kTagRuntimeContext`,
metatable: `oxygen.scripting.runtime_context`). It holds:

- `observer_ptr<engine::FrameContext>` — the active frame context
- `observer_ptr<IAsyncEngine>` — the active engine

`ScriptingModule` calls `SetActiveEngine` once at engine-attach time and
null-clears it at shutdown. The `FrameContext` pointer is **not** set globally
for the full engine phase; it is pushed and restored around each discrete scoped
block inside the phase handler (via `ScopedActiveFrameContext`). Bindings that
call `GetActiveFrameContext` receive a null observer outside those scoped
blocks. On shutdown, both are null-cleared before the Lua state is closed.

Binding code retrieves them with `GetActiveFrameContext(state)` /
`GetActiveEngine(state)`. Both return a null observer on failure; callers must
handle that case. A declared function does not need them: it reaches the scene
and the frame through its [permit](Vocabulary/Permit.h).

#### Script instance: for a slot

`ScriptingModule` runs each ready slot as one instance. The chunk returns the
table made by `oxygen.script` (`IsScriptTable` checks the registry's weak set of
such tables). The instance `self` is a plain table whose metatable indexes the
script table and which carries `self.node` (`PushSceneNode`) and the read-only
`self.params` (`PushScriptParam` per effective parameter). Hooks receive `self`
and, for per-frame hooks, `dt`. Bindings never receive a per-call context
argument; they read the active frame context and engine from the runtime context
above.

#### Events runtime: in the registry, for a session

`EventRuntime` is stored as tagged userdata under `__oxgn_events_runtime` (tag:
`kTagEventRuntime`, metatable: `oxygen.events.runtime`).

It is lazily created on first use (`EnsureRuntime`) and must be explicitly shut
down with `ShutdownEventsRuntime(state)` before the Lua state is closed, so that
all pending `lua_ref` handles for listeners and queued payloads are released in
a deterministic order.

```text
EventRuntime
  ├── buckets: event_name → phase_name → EventBucket
  │                                       └── sorted EventListener[]
  ├── id_map:  listener_id → ListenerLocation
  ├── queue:   QueuedEvent[]
  └── stats:   event_name → EventStats
```

### Descriptions and definitions

Everything that is registered is also described. For a declared area, the bridge
does both from the same generated rows. For one that is written by hand, each
`RegisterXBindings` has a `DescribeXBindings`. A description is a list of
`BindingNamespaceDescription`s: the dotted `path` under `oxygen`, the function
rows, `BindingField`s for constants and nested records, `BindingClass`es for
userdata (name, registry metatable name, method rows, `__index` properties and
operator metamethods) and `BindingTypeAlias`es for the records the functions
take and return. A class described in several files, such as `SceneNode` and its
component methods, is merged by name.

Signatures are Luau function types; a method's signature leaves out `self`. An
operator metamethod's signature is the full type, `self` included, and may be an
intersection (`((Quat, Quat) -> Quat) & ((Quat, vector) -> vector)`).

The build writes `oxygen.d.luau` from these descriptions
(`GenerateLuauDefinitions`, run by `Oxygen.Scripting.Definitions` next to the
binaries and installed to `share/oxygen/scripting`). `ScriptAnalyzer` loads it
for `AnalysisLevel::kTypes`, and the same file configures `luau-lsp` in a code
editor. Physics registers with a null `describe` and is declared `any`
([#270](https://github.com/abdes/DroidNet/issues/270)).

`Bindings_definitions_test.cpp` keeps the descriptions true:

| Test                                | Fails when                                                                                |
| ----------------------------------- | ----------------------------------------------------------------------------------------- |
| `DescriptionsCoverTheLiveApi`       | A function, member or userdata method is registered without a description, or the reverse |
| `GeneratedDefinitionsAreValidLuau`  | The generated definitions do not load into Luau                                           |
| `ExampleScriptsTypeCheck`           | A maintained example script has a type error                                              |
| `HooksKnowTheirArguments`           | A script without types is not checked in its hooks                                        |
| `SaysOnlyWhatIsCertainUnlessStrict` | A script that is not strict is told more than what is certain                             |
| `ApiTourRunsAndTypeChecks`          | The tour of every typed pack fails to run or to type-check                                |

## Areas that are written by hand

Everything from here on holds for the files `../Api/*/*Bindings.cpp` only. A
declared function needs none of it.

### Names

#### In C++

| Concept                                    | Convention                             | Example                             |
| ------------------------------------------ | -------------------------------------- | ----------------------------------- |
| Pack registration entry point              | `CreateXBindingPack()`                 | `CreateCoreBindingPack()`           |
| Namespace registration function            | `RegisterXBindings(state, oxygen_idx)` | `RegisterInputBindings`             |
| Lua C callback (internal, anonymous ns)    | `LuaXVerb`                             | `LuaInputOnAction`                  |
| Metatable registration                     | `RegisterXMetatable(state)`            | `RegisterContentUserdataMetatables` |
| Push helper (puts userdata on stack)       | `PushX(state, ...)`                    | `PushSceneNode`                     |
| Check helper (validates type, returns ptr) | `CheckX(state, idx)`                   | `TryCheckSceneNode`                 |
| Metatable name constant                    | `k...Metatable`                        | `kPhysicsBodyHandleMetatable`       |

All Lua C callbacks are defined in anonymous namespaces inside the `.cpp` file
that owns them. They are never `extern`.

#### In a script

All public names under `oxygen.<namespace>` and on userdata metatables are
**snake_case**.

```lua
oxygen.time.delta_seconds
oxygen.scene:create(name, parent?)
oxygen.assets.get_material(guid)

node.name
node.local_position = vec
node:attach_point_light(settings)
```

What can be read from a `SceneNode` is a property, as for every handle of the
[script API](../Api/README.md). A name that it does not have is a mistake, and
never `nil`.

#### Names that are gone

Debug builds install a `__index` guard on `oxygen.assets`. Accessing a removed
v0 name raises an explicit migration error such as:

```text
oxygen.assets.getMaterial was removed in v1; use oxygen.assets.get_material
```

Do not re-introduce removed names, even as aliases.

### Table or userdata

Choose the representation before writing any C++ code.

| Use **tables** for                         | Use **userdata** for                     |
| ------------------------------------------ | ---------------------------------------- |
| Plain value aggregates / option structs    | Handles of the engine (a body, an asset) |
| Libraries (`oxygen.math`, `oxygen.assets`) | Types with metamethod behaviour          |
| Simple callback closures                   | Objects with identity semantics          |
|                                            | Types owning heap-backed C++ state       |

**Vec3** uses the Luau native vector primitive (`lua_pushvector` /
`lua_isvector` / `lua_tovector`). Do not wrap it in a table or custom userdata.

Which userdata needs a tag says [no leaks](#no-leaks).

### No leaks

Luau silently ignores the `__gc` metamethod. The **only** correct destructor
mechanism for C++ objects attached to userdata is the tagged destructor API.

#### The rules at a glance

```text
Non-trivial type                   Trivial type
(shared_ptr, string, vector, …)    (raw ptr, observer_ptr, POD handles)
─────────────────────────────────  ────────────────────────────────────
lua_newuserdatatagged(tag)         lua_newuserdata (no tag)
lua_setuserdatadtor(tag, Dtor)     — no destructor needed —
new (mem) T { … }
luaL_getmetatable / lua_setmetatable
```

> Luau supports tags 0–127. They are the constants `kTag…` in
> [`LuaBindingCommon.h`](LuaBindingCommon.h). Leave gaps between subsystem
> ranges for future growth.

Every type that owns something has a tag, declared or not. The ranges:

| Range | Subsystem                                                                               |
| ----- | --------------------------------------------------------------------------------------- |
| 11–12 | Scripting contexts (`kTagRuntimeContext`, `kTagEventRuntime`)                           |
| 20–27 | Core: math types, identifiers, hashes, connections, `oxygen.time`, `oxygen.app`         |
| 30–35 | Scene: nodes, queries, the environment, lights, the scene, cameras                      |
| 40–42 | Content resources and assets (`kTagTextureResource`, `kTagBufferResource`, `kTagAsset`) |

> **Physics pack uses no tags.** All four physics handle types
> (`PhysicsBodyHandleUserdata`, `PhysicsCharacterHandleUserdata`,
> `PhysicsBodyIdUserdata`, `PhysicsCharacterIdUserdata`) are trivially
> destructible POD structs storing only `NamedType<uint32_t>` fields. They use
> untagged `lua_newuserdata` and require no destructor.

#### The destructor

The destructor signature accepted by `lua_setuserdatadtor` is
`void(lua_State*, void*)`, not `int(lua_State*)`. The sole responsibility of the
destructor is to invoke the C++ type's destructor on the raw memory; it must not
call back into Lua.

```cpp
void MyTypeDtor(lua_State* /*state*/, void* data)
{
    static_cast<MyType*>(data)->~MyType();
}
```

Register the destructor **once per tag**, inside `RegisterXMetatable`, before
any userdata of that tag is allocated.

#### One layout for several types

A single tag may cover multiple layout-compatible types that share the same
destructor. The Content pack uses this: all asset variants (`MaterialAsset`,
`GeometryAsset`, `CollisionShapeAsset`, `ScriptAsset`, `InputActionAsset`,
`InputMappingContextAsset`) are stored inside a single `AssetUserdata`
union-like struct under `kTagAsset`, differentiated by `AssetUserdataKind`.

#### References with `lua_ref`

When acquiring a reference with `lua_ref`:

- Unref on every failure path before returning from the C function.
- Unref after dispatching a callback (events: after each `InvokeListener` call
  for `once` listeners; after batch dispatch for payloads).
- Unref during explicit shutdown (`ShutdownEventsRuntime` unrefs all listener
  callbacks and queued payload refs before clearing the runtime).

The events binding is the canonical example to study for `lua_ref` lifetime
management.

### Registering

#### A namespace

A namespace's functions are one `constexpr` table of `BindingFunction` rows,
`{ name, function, signature }`, registered with `RegisterFunctions`:

```cpp
constexpr auto kLampFunctions = std::to_array<BindingFunction>({
  { "count", LuaLampCount, "() -> number" },
  { "is_lit", LuaLampIsLit, "(name: string) -> boolean" },
});

auto RegisterLampBindings(lua_State* state, const int oxygen_table_index)
  -> void
{
  const int module_index
    = PushOxygenSubtable(state, oxygen_table_index, "lamps");
  RegisterFunctions(state, module_index, kLampFunctions);
  lua_pop(state, 1);
}
```

A function cannot be registered without its Luau signature: the same row
registers it and describes it. Never call `lua_pushcfunction` and `lua_setfield`
for an API function; closures with upvalues (such as `oxygen.input.on_action`)
push the row's `function` and `name` themselves.

`PushOxygenSubtable` and `RegisterFunctions` normalize negative stack indices
before pushing, so either absolute or relative indices are safe.

#### A metatable

```text
luaL_newmetatable(state, kXMetatable)
lua_setuserdatadtor(state, kTagX, XDtor)   ← non-trivial types only
lua_pushcfunction / lua_setfield           ← __tostring, __eq, __index, __newindex
RegisterFunctions(state, -1, kXMethods)    ← methods, operator metamethods
lua_pop(state, 1)
```

Register metatables **before** any userdata of that type is pushed. For packs
with multiple userdata types (e.g. Scene), metatable registration is called
first thing in `RegisterXBindings`, before the module table is pushed. A type
whose methods live in an `__index` table (the asset userdata) registers the rows
into that table instead.

#### Methods on a declared handle

The handle of a node belongs to the bridge, which makes its metatable. The areas
that are still written by hand, such as what a node shows, add their methods to
it with `RegisterSceneNodeComponentMethods`. They reach a node with
`TryCheckSceneNode`, and give one to a script with `PushSceneNode`.

### Errors and the stack

#### What is an error

What a script is told is decided for
[the whole script API](../../../../design/scripting/script-api.md#what-a-script-is-told).
The areas by hand
[do not always do it](../../../../design/scripting/script-api.md#what-is-not-so-yet).
This is how it is done in C++:

| Situation                                                                         | Approach                                                                              |
| --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Programmer contract violation (wrong type, wrong arity, malformed argument shape) | **Hard Lua error** via `luaL_error` / `luaL_argerror`                                 |
| Runtime absence / domain state (a node that is gone, an asset that is not loaded) | **Soft return** (`nil`/`false`/empty result), with logging where operationally useful |
| Forbidden operation by rule (phase restriction, reserved names)                   | **Hard Lua error**                                                                    |
| Engine invariant breach / impossible state                                        | **`CHECK_F` (fail-fast)**                                                             |

Hard errors are intentional and script authors may use `pcall(...)` to assert
negative paths in tests and validation scripts.

Notes:

- In this codebase/toolchain, `luaL_error(...)` may be seen as returning `void`.
  In Lua C callbacks that return `int`, use:
  `luaL_error(state, "..."); return 0;`
- Do not mix contradictory contracts for the same API in different call paths.

#### A balanced stack

Every C function must leave the stack exactly as Lua expects:

- Each value returned to Lua is left on the top.
- All temporaries are popped.
- `lua_settop` or carefully tracked `lua_pop` calls must account for every
  intermediate push.

When using `lua_pcall` inside a binding (e.g. event dispatch), the traceback
function must be pushed below the callable so that its stack index remains
stable after the call frame is created.

For internal call paths that invoke Lua from C++ (phase hooks, listeners, slot
runtime rebuild), stack invariants are mandatory. Use explicit stack-top guards
(`CHECK_F` on entry/exit top equality) to fail fast on imbalance.

#### Calls into Luau are protected

Lua hard errors are non-local exits. Engine code must enforce these boundary
rules:

- All engine->Lua execution must run through protected calls (`lua_pcall` path).
- Never allow a Lua hard error to escape into unmanaged C++ call chains.
- In code paths that may raise `luaL_error`, avoid relying on post-call RAII
  cleanup of local objects.
- If a binding invokes Lua internally, traceback handler placement and cleanup
  must be deterministic on both success and failure.

#### Checklist

Before merging a binding change, verify all items:

- Contract is explicit: hard error vs soft return is documented and tested.
- Wrong argument shapes/types are covered by negative-path tests (`pcall`).
- Missing-runtime-state behavior (entity missing/context absent) is tested.
- Stack top is balanced across all returns and all error paths.
- No temporary Lua stack objects are leaked (including traceback handlers).
- `CHECK_F` is used only for engine invariants, not user/script misuse.

### Phases

Which phase allows what is decided in
[the design](../../../../design/scripting/script-api.md#when-what-is-allowed).
The `ScriptingModule` runs scripts in these phases:

| Engine phase        | Event phase string   | Scripts executed                             | The tree of nodes can change |
| ------------------- | -------------------- | -------------------------------------------- | ---------------------------- |
| `OnFrameStart`      | `"frame_start"`      | Event listeners only                         | No                           |
| `OnFixedSimulation` | `"fixed_simulation"` | `on_fixed_simulation` hook + event listeners | No                           |
| `OnGameplay`        | `"gameplay"`         | `on_start`, `on_gameplay` + event listeners  | No                           |
| `OnSceneMutation`   | `"scene_mutation"`   | `on_scene_mutation` + event listeners        | **Yes**                      |
| `OnFrameEnd`        | `"frame_end"`        | Event listeners only                         | No                           |

A declared function says it with its permit, such as `ChangingTree`, and the
bridge checks it. A function by hand asks `GetActiveEventPhase` itself.

Physics has its own checks on top, in `PhysicsBindingsCommon.cpp`: one for
putting a body on a node, one for orders, and one for contacts.

### Changing a binding

A new area is [declared](../Api/README.md). This is for a function that an area
by hand needs before it moves. Follow these steps in order. Skipping lifecycle
steps is the leading cause of hard-to-debug memory leaks and GC crashes.

#### Step 1: decide where it lives

Choose the target pack and namespace. If the feature does not fit an existing
namespace, create a new `BindingNamespace` entry in the pack's namespace array
and a corresponding `RegisterXBindings` function.

#### Step 2: choose the representation

Apply the [table above](#table-or-userdata). If in doubt: does the object own
any heap memory or non-trivial C++ members? If yes, it needs tagged userdata
with a destructor.

#### Step 3: implement the registration

```text
../Api/<Pack>/
  XBindings.h       ← declaration of RegisterXBindings (and PushX/CheckX if any)
  XBindings.cpp     ← implementation
```

In `XBindings.cpp`:

1. Define the destructor (if non-trivial).
2. Implement `RegisterXMetatable` — create metatable, register dtor, register
   metamethods and methods.
3. Implement `RegisterXBindings` — push subtable, `RegisterFunctions` with the
   function table, pop.
4. Implement `DescribeXBindings` — return the namespace, class and type
   descriptions ([definitions](#descriptions-and-definitions)).
5. Implement `PushX` and `CheckX` if the type is referred to from other files.

#### Step 4: register it with the pack

Add `{ name, RegisterXBindings, DescribeXBindings }` to the pack's
`BindingNamespace` table in its `BindingPack.cpp`. The coverage test fails until
every registered function and method is described.

#### Step 5: check what it needs

For each public function:

- Document which contexts it needs (`GetActiveFrameContext`, `GetActiveEngine`).
- Define explicit, tested behavior for each context-absent case (nil, false, or
  hard error, as in [what is an error](#what-is-an-error)).

#### Step 6: write tests

Add or extend a `Bindings_x_test.cpp` in `src/Oxygen/Scripting/test` covering:

| Test category              | What to verify                                                      |
| -------------------------- | ------------------------------------------------------------------- |
| Surface exposure           | Namespace exists; expected functions are callable                   |
| Happy path                 | Correct return values under valid conditions                        |
| Type/shape contract errors | `luaL_error` is raised for programmer misuse (validate via `pcall`) |
| Missing context            | Returns nil/false or raises error per documented contract           |
| Protected-boundary safety  | Internal engine->Lua calls remain protected and stack-balanced      |
| Lifecycle                  | Disconnect / unref / cleanup is safe to call multiple times         |

### Where to look

| Pattern                                           | File                                                                      |
| ------------------------------------------------- | ------------------------------------------------------------------------- |
| `lua_ref` lifecycle + event dispatch              | `EventRuntime.cpp`                                                        |
| Tagged userdata + shared layout (`AssetUserdata`) | `../Api/Content/ContentBindingsCommon.cpp`, `ContentUserdataBindings.cpp` |
| Trivial POD userdata — untagged, no destructor    | `../Api/Physics/PhysicsBindingsCommon.cpp`                                |
| Multi-sub-namespace pack with single dispatcher   | `../Api/Physics/BindingPack.cpp`                                          |

The tests are `src/Oxygen/Scripting/test/Bindings_*_test.cpp`, one file for each
group of functions.

### Common mistakes

| Mistake                                                   | Consequence                                                          | Correct approach                                                             |
| --------------------------------------------------------- | -------------------------------------------------------------------- | ---------------------------------------------------------------------------- |
| `__gc` metamethod on userdata                             | Silently ignored by Luau; every owned C++ object leaks               | Use `lua_setuserdatadtor` with a tagged allocator                            |
| `lua_newuserdata` for non-trivial type                    | GC frees memory without calling C++ destructor                       | Use `lua_newuserdatatagged` + register dtor                                  |
| `lua_touserdata` without tag check                        | Type confusion, bad cast, potential crash                            | Always verify `lua_userdatatag` before casting                               |
| Orphaned `lua_ref`                                        | Lua values kept alive indefinitely, potential dangling callbacks     | Unref on all exit paths; unref during shutdown                               |
| Mixed error semantics in one namespace                    | Inconsistent API surface for script authors                          | Pick one strategy (hard error or soft fallback) per namespace                |
| Unbalanced stack                                          | Subsequent API calls read wrong values; hard to diagnose             | Count every push/pop; use `lua_gettop` assertions in debug builds            |
| Reusing unstable relative stack indices after pushes/pops | Reads/writes wrong stack slot, latent corruption                     | Normalize/refresh indices before stack mutations; avoid stale cached indices |
| Unprotected engine->Lua call                              | Lua non-local exit crosses C++ frames; undefined behavior risk       | Always execute engine->Lua via protected call wrappers                       |
| Relying on RAII after `luaL_error` path                   | Cleanup code may be skipped due to non-local exit                    | Do not place required cleanup after potential hard-error calls               |
| Namespace registered but not in pack list (or vice versa) | Functions silently absent from `oxygen.*`                            | Always update both the pack array and the header                             |
| Scene mutator without phase gate                          | Mutations during rendering or read phases; non-deterministic crashes | Ask `GetActiveEventPhase` before anything else                               |
| Calling `RegisterXMetatable` after first `PushX`          | `luaL_getmetatable` returns nil; userdata left without metatable     | Register metatables at pack registration time, before any push               |

**Lifecycle correctness is not optional.** If a binding can retain ownership,
references, or heap-backed C++ state, treat it as a lifecycle-sensitive feature
first — and only then as a Lua API design problem.

Correct lifecycle + deterministic fallback behavior is the non-negotiable
baseline. API ergonomics come after.
