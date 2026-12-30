# Oxygen Control

`Oxygen.Control` runs the commands of a running program, whoever sends them, and
lets other programs send them too. The [host](../../../design/runtime/host.md)
sets it up, so code in a module or an example only uses it; a tool, a test or an
agent uses it from outside.

## Sending a command

From code, `CommandDispatcher` runs a command at the start of the next frame. A
module of the host reaches it through `HostContext::commands`:

```cpp
// A button: the line is what somebody would type.
host.commands->PostLine("ngin.pause", { .source = CommandSource::kUi });

// A coroutine that needs the answer.
auto step = engine.GetCommands().BindJson("ngin.step", { { "frames", 3 } });
const auto result
  = co_await host.commands->Run(std::move(step).value(), {});
```

From outside, start the program with `--control`. It writes a file with its port
and a token to `%LOCALAPPDATA%\Oxygen\control`. Connect, and send one JSON
object a line:

```json
{"jsonrpc":"2.0","id":1,"method":"rpc.hello","params":{"token":"…","client":"agent","json":true}}
{"jsonrpc":"2.0","id":2,"method":"cmd.list"}
{"jsonrpc":"2.0","id":3,"method":"cmd.describe","params":{"name":"ngin.step"}}
{"jsonrpc":"2.0","id":4,"method":"ngin.step","params":{"frames":3}}
```

A program in which people type does not have to understand what they type:
`cmd.run` takes the line, and answers with what each of its commands has said.

```json
{
  "jsonrpc": "2.0",
  "id": 5,
  "method": "cmd.run",
  "params": { "line": "ngin.pause; gfx.vsync false" }
}
```

With `json`, answers have their values in `data`. Without it, they have their
text in `output`. A command that has nothing to tell answers with neither.

`cmd.list` gives the name of every command of this program, and what it does.
`cmd.describe` tells of one what it takes and gives. `cvar.list` and `cvar.get`
do the same for variables.

## The parts

| Part                | What it is for                                                         |
| ------------------- | ---------------------------------------------------------------------- |
| `CommandDispatcher` | Runs each command as a job, and has the commands that need jobs        |
| `EventLog`          | Keeps what has happened, numbered, for whoever asks or subscribes      |
| `ControlServer`     | Lets programs on the same computer send commands and follow the events |

All of them belong to the host and run on the main thread. The dispatcher and
the server are activated in the host's nursery, so that a job can outlive the
module that has started it. Events may be published from any thread.

To publish events of your own, choose a topic and say in your own document what
its data holds. Ask `HasInterest` first when they cost something to produce.

## The events of this module

| Topic     | Data                                                                                                                                                            |
| --------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `command` | `job`, `commands` (`command`, `args` each), `source`, `status`, `start_frame`; `client` for remote jobs, `line` for console lines, `error` when the job failed. |
| `log`     | `severity` (`info`, `warning`, `error`, `fatal`), `channel` (the name of the source file, or `script` for what scripts print), `text`. While the server runs.   |

## Where to go next

- [Commands](../../../design/runtime/commands.md): when a command runs, in which
  order, and what its answer promises.
- [Remote control](../../../design/runtime/remote-control.md): how a program
  comes in, the methods of the connection, and the numbers of the errors.
- [`Oxygen.Commands`](../Commands/README.md): how to write a command.
- [The player](../Player/Schemas/oxygen.player-protocol.schema.json): the events
  of the player.
