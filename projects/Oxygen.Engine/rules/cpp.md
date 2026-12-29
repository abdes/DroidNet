# C++

**Code has zero `clang-tidy` warnings and is modern C++, from the first edit.**
`.clang-tidy` holds the checks and `.clang-format` the layout: know them, and
read a good file of the same module before you write. Correct a warning in the
code, the old ones too in a file you change. Suppress one only where the check
is wrong, with the reason.

What follows is what the tools cannot tell you.

## Language

- The engine is C++23, without native RTTI: use its own type system.
- What a host includes is C++20, transitive headers too. Keep C++23 types out of
  it, and use Oxygen's `Result` in APIs for a host. A header in `Internal/` is
  not private by its folder alone: check the CMake `FILE_SET` that installs it.
- Keep coroutines to the work that suspends, and the rest in ordinary functions.
  MSVC refuses a coroutine that grows too large (C4737), in Release only. Split
  it; never suppress the warning.

## Use what exists

- Axes, directions and units come from
  [Core/Constants.h](../src/Oxygen/Core/Constants.h) (+Z up, -Y forward). Never
  restate or override them.
- Look in `Base` first: `Result`, `observer_ptr`, `NamedType`, `ScopeGuard`,
  `Macros.h`. Use `oxygen::serio` for binary data; cooked layouts belong to
  `Oxygen.Data`.
- **Export functions one by one,** with `OXGN_*_API` or `OXGN_*_NDAPI`. Never
  export a whole class.

## Design

- A destructor or a release never throws, and never waits for the GPU.
- Shared ownership needs a lifetime that is really shared. Avoid it in work done
  for each frame, and never create a cycle.
- **A cast between the types of two owners hides a mistake.** Find which type is
  wrong and correct it there. No tool reports it.
- **Give each rule of a validation its own named `bool`,** which says what is
  right: `in_region`, `holds_whole_rows`. No single `if` with many conditions.
- Keep different failures different: busy, invalid input, over budget,
  allocation failed, submission uncertain. Convert them once, at the edge of the
  service.
- Production shaders and hot paths hold no code for tests.

## Names and layout

- Types, functions and template parameters are `UpperCamelCase`; constants and
  enumerators `kUpperCamelCase`; variables and namespaces `snake_case`. Fields
  of a class end with an underscore, those of a struct do not. A local that
  holds the value of a `NamedType` starts with `u_`.
- Put a comma after the last element of a list on several lines.
- Write the skills of a `NamedType` one on each line, between `clang-format off`
  and `on`, as `EventNumber` in [EventLog.h](../src/Oxygen/Control/EventLog.h).
- Protect an order of includes that matters with `clang-format off` and `on`,
  and one that looks unused with `IWYU pragma: keep`. Say why.
- The license header is the one of the project: BSD-3-Clause for the engine.
