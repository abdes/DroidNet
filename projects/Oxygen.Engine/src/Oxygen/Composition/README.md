# Composition

Gives any C++ class the components it needs, when it needs them. A component is
data or does work, says which others it needs, and is asked for by its type,
without RTTI and across DLLs. Scene nodes, the graphics backends, the platform
and input events are made this way. The module also has the type system that all
of this stands on.

```cpp
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>

class Transform final : public oxygen::Component {
  OXYGEN_POOLED_COMPONENT(Transform)
public:
  int x { 0 };
};

class Lamp final : public oxygen::Component {
  OXYGEN_COMPONENT(Lamp)
  OXYGEN_COMPONENT_REQUIRES(Transform)
};

class Crane final : public oxygen::Composition {
  OXYGEN_TYPED(Crane)
public:
  Crane()
  {
    AddComponent<Transform>();
    AddComponent<Lamp>(); // throws when there is no Transform
  }
};

Crane crane;
crane.GetComponent<Transform>().x = 3;
```

## How it works

**A thing decides about its components.** Everybody can ask for them. To add,
remove, replace and share them is for the class, which opens these functions
with `using` if others may call them. It can refuse a change with `Allows`. What
a component needs cannot be removed while that component is there.

**A component keeps its address** until it is destroyed. How you ask for it says
how long you may use it:

| Function                          | When it is not there | Good for                                            |
| --------------------------------- | -------------------- | --------------------------------------------------- |
| `GetComponent`                    | Throws               | The thread that changes the thing, until it does so |
| `FindComponent`                   | Null                 | Any thread, while its `ReadingScope` is open        |
| `ReadComponent`, `WriteComponent` | Returns false        | Threads that change the content of a component      |

**A `ComponentStore` has the components of many things**, such as those of a
scene. A thing that is made without one uses the store of the process. The macro
in the component class says how the store keeps it:

| Macro                       | Use it for                                                                          |
| --------------------------- | ----------------------------------------------------------------------------------- |
| `OXYGEN_COMPONENT`          | Most components. Each has memory of its own                                         |
| `OXYGEN_POOLED_COMPONENT`   | Types with thousands of components. They lie next to each other                     |
| `OXYGEN_COMPONENT_LISTED`   | In addition, when somebody asks the store for all things that have such a component |
| `OXYGEN_COMPONENT_REQUIRES` | In addition, to name the components that it needs                                   |

**A copy of a thing has the same components, and a clone has its own.** To be
cloned, a class derives from `CloneableMixin`, and each of its components says
that it can be cloned.

A store ends after its things, and the module that defines a pooled component
stays loaded for as long as the store.

## Where to go next

- [How things are made of components](../../../design/composition/README.md):
  why it is built like this, and what is promised.
- [The type system](../../../design/type-system/README.md): how a class gets its
  type, and what one can ask about it.
- [The benchmarks](Benchmarks/Composition_benchmark.cpp): what it costs to find
  components, to go over them, and to make things.
