# Oxygen Engine

`Oxygen.Engine` runs a game: it makes one frame after another, gives each part
of the program its turn, and tells all of them how much time has passed. Input,
physics, scripts, the renderer and the game itself are modules that join it.
Whoever writes an application or a new part of the engine uses it. How a program
gets a window and starts an engine is the business of the
[host](../../../design/runtime/runtime-host.md).

## Writing a module

A module says who it is, when it wants its turn, and in which phases. This one
turns a crane:

```cpp
#include <Oxygen/Core/EngineModule.h>

using oxygen::observer_ptr;
using oxygen::core::PhaseId;
namespace engine = oxygen::engine;

class CraneModule final : public engine::EngineModule {
  OXYGEN_TYPED(CraneModule)

public:
  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "CraneModule";
  }

  // After the scripts, before the physics.
  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return engine::ModulePriority { 600U };
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return engine::MakeModuleMask<PhaseId::kGameplay>();
  }

  auto OnGameplay(observer_ptr<engine::FrameContext> context)
    -> oxygen::co::Co<> override
  {
    using Seconds = std::chrono::duration<float>;
    const auto delta = Seconds { context->GetGameDeltaTime().get() }.count();
    angle_ += speed_ * delta;
    co_return;
  }

private:
  float speed_ { 0.5F };
  float angle_ { 0.0F };
};
```

It joins where the program is put together, in the function that the application
gives to `RunHost`:

```cpp
return oxygen::host::RunHost(std::move(config),
  [](oxygen::AsyncEngine& engine, oxygen::host::HostContext&) -> void {
    oxygen::host::RegisterRequiredModule(
      engine, std::make_unique<CraneModule>());
  });
```

A complete small application is
[VortexBasic](../../../Examples/VortexBasic/main_impl.cpp).

## How it works

```mermaid
flowchart LR
  loop["AsyncEngine<br/>the loop"] --> manager["ModuleManager<br/>who has a turn"]
  loop --> time["TimeManager<br/>how much time"]
  manager --> modules["Modules"]
  modules <--> context["FrameContext<br/>what they share"]
  time --> context
```

- **A frame is a fixed row of phases.** A module has a function for each phase
  in which it takes part. The next phase begins when all modules have finished.
- **Turns run on the main thread.** A module that has much to compute sends it
  to the thread pool and waits for it with `co_await`. The others go on.
- **A module that lets an exception out is removed**, and the rest goes on.
- **Pause, single steps and play sessions** are requests to the engine. They
  count from the next frame.

From inside a module, `IAsyncEngine` is the way to everything else: the console
and the commands, the asset loader, the graphics, and the other modules with
`GetModule<T>()`.

## Where to go next

- [The engine core](../../../design/engine/README.md): the designs of the frame,
  the modules, the time, what may run on other threads, pause and sessions,
  start and stop.
- [Coroutines](../../../design/engine/coroutines.md): why the engine is built on
  them, and who owns a task.
- [OxCo](../OxCo/README.md): how to write and start one.
- [Commands](../Commands/README.md) and [console](../Console/README.md): how a
  module offers commands and variables.
- [Runtime host](../../../design/runtime/runtime-host.md): windows, views and
  the start of a program.
