# Oxygen.Engine

## What to read

| Work                            | Must read                             |
| ------------------------------- | ------------------------------------- |
| Any C++ code, tests included    | [C++](rules/cpp.md)                   |
| Tests                           | [Native tests](rules/native-tests.md) |
| Builds, `oxytidy`, dependencies | [Building](rules/building.md)         |
| Reviewing a whole subsystem     | [Code review](rules/code-review.md)   |

## Rules

- Existing capabilities to look at first: Base utilities, Nexus
  identity/publication/retirement, Graphics resources and the renderer upload
  and feedback services.
- The engine knows nothing of the applications built on it. Its code, designs
  and rules speak of a host or a tool, never of a particular one.
- Expose stable capabilities to hosts. Keep private headers, renderer internals
  and cooked binary layouts behind supported APIs.
- Build renderer features in Vortex. Retired `Oxygen.Renderer` is neither a
  fallback nor an implementation reference. Ground parity decisions in the
  relevant UE5.7 source/shaders and cite those references in the owning design.
- Before public release, tools and runtime readers accept only the current
  cooked formats defined by `Oxygen.Data`. Share those definitions; do not add
  private version pins, compatibility readers or legacy-format fallback paths.
  Recook maintained content when formats change.
- The maintainer runs the engine builds and `oxytidy`: give the complete
  commands, as [building](rules/building.md#who-runs-what) shows. **You run the
  tests** once it is built.
