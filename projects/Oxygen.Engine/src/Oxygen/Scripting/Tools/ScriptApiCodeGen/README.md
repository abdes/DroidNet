# ScriptApiCodeGen

Reads the C++ declarations of the [script API](../../Api) with Clang, and writes
down what C++ cannot tell a program about them: the names of functions,
parameters, fields and enumerators, and their comments. The
[bridge](../../Bindings/Bridge) does everything else in ordinary C++. The build
of Scripting runs it, and whoever adds a function for scripts never calls it.

To add a function, declare it in a header of the API with a comment, and define
it beside:

```cpp
//! Takes the light away from the node. False when it has none.
auto DetachLight(const Changing& now, SceneNode& self) -> bool;
```

The next build makes `node:detach_light()` of it. How to do everything else is
in [the script API](../../Api/README.md#change-something).

What a script sees follows from the names in C++:

| C++                                              | Script                                     |
| ------------------------------------------------ | ------------------------------------------ |
| `QuatNormalize(now, q)` in the namespace `math`  | `oxygen.math.quat_normalize(q)`            |
| `DetachLight(now, self)`                         | `node:detach_light()`                      |
| `GetKind(now, self)`                             | `light.kind`, which is only read           |
| `SetName(now, self, name)` with a `GetName`      | `node.name = name`                         |
| `SetMaterial(now, self, m)` with `\write_only`   | `surfaces.material = m`, which is only set |
| `GetSettings(now, self)` and `SetSettings`       | `light.range = 12`, and `light:set{}`      |
| `kWorld` in the namespace `conventions`          | `oxygen.conventions.world`                 |
| `kTime` right in `api`, of a class with a handle | The object `oxygen.time`                   |
| `Script(state)` right in `api`                   | `oxygen.script{}`                          |
| `Mat4Mul(now, a, b)` with `\operator Mat4.__mul` | `a * b`, and nothing else                  |

Every field of a settings struct is there for scripts, and a new one is too. To
keep one from them, the header of the API says so:

```cpp
template <> struct ScriptView<scene::SpotLightSettings> {
  static constexpr auto kBeside = &scene::SpotLightSettings::common;
  static constexpr auto kHidden = std::tuple { &scene::SpotLightSettings::range };
};
```

For an enumeration, `kHidden` is a `std::array` of values. A hidden name has no
line in the generated files, and a script that uses it makes a mistake like with
any other unknown name.

`kRefusable` names, in the same way, what the scene can refuse although the
value makes sense. A script can read such a setting as a property, and only
`set` changes it, because an assignment could not answer.

## What it writes

The files are versioned, and each is made for reading in a review:

| File                          | Holds                                               |
| ----------------------------- | --------------------------------------------------- |
| `Generated.<Header>.h`        | The names, and what each function is for a script   |
| `Generated.<Header>.cpp`      | A check for each type, with a message that names it |
| `Api/Generated.ScriptApi.h`   | What each module registers                          |
| `Api/Generated.Manifest.json` | The hashes of all files that were read and written  |

When the manifest matches, nothing is read and Clang is not needed. Otherwise
the tool looks for libclang in the installed LLVM, or takes the one that
`--libclang-file` names. When something is wrong, it lists every fault with its
file and line, and leaves all files as they were.

## Its modules

- `reader` is the only one that knows Clang. It makes a `model` of the headers.
- `writer` makes C++ of the model.
- `manifest` knows whether something has changed.

Tests: `python -m pytest tests/ -v`, registered with CTest as
`Oxygen.Scripting.ScriptApiCodeGen.Tests`. Those that read C++ need LLVM, and
are skipped without it.

The [design](../../../../../design/scripting/script-api-generation.md) says why
it is made like this.
