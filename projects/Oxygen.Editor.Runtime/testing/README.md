# Oxygen.Editor.Runtime.Testing

The test kit of `Oxygen.Editor.Runtime`: what the tests of the parts that send
commands to an engine use instead of one that runs. Only test projects reference
it.

- `FakeEngineCommands` is an `IEngineCommands` in memory: the test says which
  commands and variables the engine has, starts and ends it, and reads what was
  asked. It answers `cmd.list`, `cmd.describe`, `cvar.list` and `cvar.get` as
  the engine does, and a typed line as the test decides.
