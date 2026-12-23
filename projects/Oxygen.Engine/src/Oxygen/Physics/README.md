# Physics in Oxygen

Physics makes the objects of a scene fall, block, swing and flutter, and tells
the game what they touch. It is for people who make levels, who say how objects
behave, and for people who write game code or scripts, who push them and ask
about them. The computing is done by
[Jolt](https://github.com/jrouwe/JoltPhysics), behind an interface that is the
engine's own.

It is made of two modules. `Oxygen.Physics`, in this folder, simulates bodies
and knows nothing of scenes. [`Oxygen.PhysicsModule`](../PhysicsModule) ties
those bodies to the nodes of a scene, frame by frame.

## Quick start

A host that wants physics registers the module once:

```cpp
engine.RegisterModule(std::make_unique<oxygen::physics::PhysicsModule>(
  oxygen::engine::kPhysicsModulePriority));
```

From then on, a node can get a body. This crate falls:

```cpp
using namespace oxygen::physics;

auto module = engine.GetModule<PhysicsModule>();
if (!module) {
  return; // this host has no physics
}
auto physics = oxygen::observer_ptr<PhysicsModule> { &module->get() };

body::BodyDesc desc {};
desc.type = body::BodyType::kDynamic;
desc.shape = BoxShape { .extents = { 0.4F, 0.4F, 0.4F } }; // half of each side
desc.initial_position = { 0.0F, 0.0F, 5.0F };              // in the world

const auto crate = ScenePhysics::AttachRigidBody(physics, node, desc);
```

And this pushes it, from game code:

```cpp
if (crate) {
  const auto pushed = physics->Bodies().AddImpulse(
    physics->GetWorldId(), *crate, { 0.0F, -20.0F, 0.0F });
}
```

Most bodies are not made in code. The author of a scene describes them in a file
beside it, and the cook turns that file into an asset. The
[PhysicsDomains](../../../Examples/Showcase/Content/Scenes/PhysicsDomains/README.md)
scene has one of each kind.

## How it works

**Each object has one mover.** The type of its body says who that is, and
everybody else only reads where the object is:

| Body                   | Moved by       | For example      |
| ---------------------- | -------------- | ---------------- |
| Static                 | Nobody         | A wall, terrain  |
| Kinematic, a character | The game       | A lift, a player |
| Dynamic, a soft body   | The simulation | A crate, a flag  |

So the game moves a lift by moving its node. It never does that with a crate: it
gives it a push.

**The simulation advances in equal steps**, 60 a second, whatever the rate of
the picture. The steps of a frame come first, and game code after them. A push
therefore works from the next step on.

```mermaid
flowchart LR
  file([Physics file]) -->|cook| asset[("Cooked<br/>physics")]
  asset --> module["Physics<br/>module"]
  game([Game code,<br/>scripts]) --> module
  module <-->|places| scene["Scene"]
  module -->|handles| sim["Oxygen.Physics"]
  sim --> jolt["Jolt"]
```

**The shape of an object is not its picture.** Its author chooses it: a box for
a crate, triangles for an arch that the player walks through. A node without a
body does not exist for physics.

**Lengths are in metres, masses in kilograms, and Z is up**, as everywhere in
the engine.

Much is described that is not built yet, such as smooth motion between two
steps, or characters that climb stairs. Each design says what is missing, and
the [roadmap](../../../ROADMAP.md#open-items-of-physics) lists it.

## Where to go next

| You want to                                                          | Read                                                                    |
| -------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| Say how the objects of a scene behave                                | [Physics authoring](../../../design/physics/physics-authoring.md)       |
| Know what the physics of a scene is, and how it is tied to its nodes | [Physics scene](../../../design/physics/physics-scene.md)               |
| Know how physics files are cooked, and what is refused               | [Cooking physics](../../../design/cooking/physics.md)                   |
| Move objects, or know when their places change                       | [Scene and simulation](../../../design/physics/scene-and-simulation.md) |
| Hear about contacts, cast a ray, use a zone                          | [Contact and queries](../../../design/physics/contact-and-queries.md)   |
| Work on this module, or put another library behind it                | [Physics backends](../../../design/physics/physics-backends.md)         |
| Use physics from a script                                            | [Physics scripting](../../../design/scripting/physics-scripting-api.md) |
| See a small program that does all this in code                       | [Physics example](../../../Examples/Physics/README.md)                  |
