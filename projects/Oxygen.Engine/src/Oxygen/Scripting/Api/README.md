# Script API

What scripts find in the table `oxygen`, one folder for each module. To see what
scripts can do with something, open its header: [the lights](Scene/Lights.h), or
[the time](Core/Time.h). Everything else about it stands beside:

| File                                         | What it is                                                                                                                                             |
| -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `Lights.h`                                   | What scripts get, with the comments that their authors read                                                                                            |
| `Lights.cpp`                                 | What it does                                                                                                                                           |
| `Generated.Lights.h`, `Generated.Lights.cpp` | Its names and its binding. Never edit them: the build writes them                                                                                      |
| `Handles.h`                                  | How scripts hold the types of the module, such as a `Light`                                                                                            |
| `…Bindings.h`, `…Bindings.cpp`               | Still [written by hand](../Bindings/README.md#areas-that-are-written-by-hand). They go when the [area moves](../../../../plan/script-api-migration.md) |
| `BindingPack.cpp`                            | Registers the module                                                                                                                                   |

What makes it work is in [Bindings](../Bindings/README.md), and knows no module.

What scripts may expect of every function, and how a name, an answer and an
error are chosen, are the
[rules of the script API](../../../../design/scripting/script-api.md#how-the-api-is-made).
Read them before you declare something.

## Change something

| You want to                                             | Do this                                                                                              |
| ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| Offer a setting of the engine                           | Nothing. A new field of a settings struct is there after the next build                              |
| Keep a setting from scripts                             | Name it in the `kHidden` of its `ScriptView`                                                         |
| Have a setting that can be refused                      | Name it in the `kRefusable` of its `ScriptView`. It has no assignment then                           |
| Add a function, a method, a property                    | Declare it in the header with a comment, and define it in the source                                 |
| Offer something else than a setting                     | Hide it, and declare a `Get…` and a `Set…` of your own                                               |
| Offer a constant                                        | `inline constexpr auto kWorld = …` in the header, with a comment                                     |
| Take values that only Luau has                          | Declare `auto Info(lua_State* state) -> int`, with its type as `\luau (...any) -> ()` in the comment |
| Offer an operator                                       | Add `\operator Quat.__mul` to the comment of its function                                            |
| Have a property that is only set                        | Add `\write_only` to the comment of its `Set…`                                                       |
| Hold a new type                                         | Give it a `Handle` in `Handles.h`                                                                    |
| Have one handle for each thing                          | Give the `Handle` a `PushIdentity`. Then it can be the key of a table                                |
| Return what is there with the thing                     | `WhileThere<T>`. It is `T` in the definitions, and `nil` when the thing is gone                      |
| Return what a thing can lack                            | `std::optional<T>`. It is `T?` in the definitions                                                    |
| Take an argument that may be left out, but not be `nil` | `MayLeaveOut<T>`                                                                                     |
| Add an area                                             | Add a header to the folder, and build. The table has the name of its namespace                       |

A function that takes `lua_State*` is the only one that checks its arguments and
the phase itself. For all others, the bridge does it before they run.

How names are written, and what the generator refuses, is in
[ScriptApiCodeGen](../Tools/ScriptApiCodeGen/README.md). Why it is made like
this is in the [design](../../../../design/scripting/script-api-generation.md).
