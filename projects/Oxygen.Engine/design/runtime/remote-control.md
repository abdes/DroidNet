# Remote control

- **Purpose:** How another program, such as a tool, a test or an agent, finds a
  running application, drives it, and follows what happens in it.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A running application can open a door for programs on the same computer. Through
it comes every [command](commands.md) that a person can give, and nothing else
has to be written for it. The program finds the door through a small file, shows
a secret that only this user can read, and from then on it plays, pauses, steps,
changes the view, presses the keys of the game, and closes the window. It gets
pictures straight from the renderer, sees what happens, and can catch up on what
it has missed.

## Why

An agent is asked: "Why does the crane stop half way?" It has changed a script,
and wants to see if this helps. So it has to start the harbour, let it run for
two seconds, stop it, go on in single frames, and read what the scripts have to
say. In between, a person looks at the same window, and presses a button.

It could move the mouse and look at pictures of the screen. This is slow, and it
breaks when a button moves. It could write a test program. Then it tests the
test program, and not the harbour as the player gets it.

What it needs is to do what a person does, in the same program, with answers
that it can trust: this has worked, this has failed, and this is why.

## What happens

| #   | Situation                                                   | What happens                                                                          |
| --- | ----------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| W1  | An application is started with `--control`                  | It listens, and writes a file that says where                                         |
| W2  | A program connects and shows the secret                     | It can run every command                                                              |
| W3  | It has a wrong secret, or none                              | It is told so, and the connection is closed                                           |
| W4  | It has never seen this application                          | It asks for the list of commands. It needs no other description                       |
| W5  | It starts a game, and wants to know when the scene is there | The answer to "play" comes then, with the camera or the reason why not                |
| W6  | It sends ten requests without waiting                       | Each is answered when it is done, with its number                                     |
| W7  | It wants to follow the log and the errors of scripts        | It subscribes to them, and gets each one as it happens                                |
| W8  | It thinks for a minute and does not listen                  | It asks for all that has happened since, and gets it                                  |
| W9  | A person clicks in the window meanwhile                     | It sees the click, as the command that it is                                          |
| W10 | It connects, starts something long, and goes away           | The command goes on. Its outcome is in the events                                     |
| W11 | A tool has started the application, and crashes             | The application ends too, when the tool had asked for this                            |
| W12 | Three harbours run at the same time                         | Each has its file, with the name that was given to it. The window shows the same name |
| W13 | An application is killed, and its file stays                | The next one that starts removes it                                                   |
| W14 | It wants to see the harbour                                 | It gets the picture as the renderer has drawn it, or only its shadows, or its normals |
| W15 | It wants to steer the ship                                  | It holds the key for 30 frames, and is told when this is over                         |
| W16 | A program sends nonsense                                    | It is told what is wrong. The application goes on                                     |

## The idea

**The door is as wide as the window: what can be done in it can be done through
it, and what is seen there can be followed.**

```mermaid
flowchart LR
  agent(["Agent, tool,<br/>test"]) <-->|requests,<br/>answers| server["Control<br/>server"]
  server -->|commands| dispatcher["Dispatcher"]
  person(["Person"]) -->|clicks, keys| dispatcher
  dispatcher --> log["Event<br/>log"]
  parts["Player, scripts,<br/>log"] --> log
  log -->|events| server
```

- **The server adds no abilities.** It has five methods of its own, all of them
  about the connection. Everything else is a command, under its own name.
- **Two directions.** Requests go in and get one answer each. Events come out,
  whoever has caused them.
- So a command that somebody adds tomorrow can be used from outside tomorrow, by
  an agent that has never heard of it.

## Terms

- **Client**: a program that is connected.
- **Discovery file**: says where an application listens, and what the secret is.
- **Token**: the secret, new for each run.
- **Owner**: the one client that the application belongs to, if somebody claims
  this.
- **Event**: something that has happened, with a number and a topic.
- **Topic**: a kind of events, such as `log` or `lifecycle`.

## Design

### Parts

| Part                                                       | It decides                                      | It refuses to                |
| ---------------------------------------------------------- | ----------------------------------------------- | ---------------------------- |
| [Control server](../../src/Oxygen/Control/ControlServer.h) | Who may come in, and who gets which answer      | Know what a command does     |
| [Dispatcher](commands.md#when-it-runs)                     | When a command runs                             | Know that there is a network |
| [Event log](../../src/Oxygen/Control/EventLog.h)           | The number of an event, and how long it is kept | Know who listens             |
| [Host](host.md)                                            | If there is a door, and what name it has        | Open one unasked             |

What they promise:

- A request gets one answer. A request without a number gets none, as JSON-RPC
  wants it.
- An answer comes after the effect of the command. Whoever waits for it can rely
  on the frame that follows.
- Events have numbers without gaps. Who asks for what was missed gets it, or is
  told how many are lost.
- What a client sends can fail its own request, or cost it its connection. It
  cannot harm the application or other clients.

### Who may come in

The server listens only for programs on the same computer. Whoever connects must
first say hello, with the token. It stands in a file that only this user can
read. So whoever can use the door could also start and end the program without
it, and it is no weaker than that.

The application opens the door only when it is asked to: with `--control`, or in
what it was started with. It is made for development.

**The file** is written to one folder for each user, whole or not at all. Its
name is the number of the process. A tool that has started an application waits
for the file with this number. Somebody who comes later looks through the folder
and finds the name, the application, its [workspace](workspace.md), when it was
started and with which command line.

```json
{
  "protocol": 1,
  "pid": 41236,
  "application": "Oxygen Player",
  "name": "left",
  "workspace": "C:\\Users\\ada\\AppData\\Local\\Oxygen\\games\\player",
  "started": "2026-10-13T17:23:04Z",
  "command_line": "Oxygen.Player.exe --control --control-name left",
  "port": 50513,
  "token": "9f2c…"
}
```

**The name** is what tells three harbours apart (W12). A person sees it in the
title of the window, `Oxygen Player [left]`, and a program in the file.

### Owners

Usually an application belongs to nobody. Clients come and go, and it goes on. A
command that a client has started does not end when the client leaves (W10): an
agent starts a load, and somebody else reads how it went. Who wants to stop it
says so.

A tool that starts an application for itself does not want it to be left over
(W11). So it asks for `exit_when_owner_leaves`, and says in its hello that it is
the owner. When its connection ends, for whatever reason, the application gives
itself the command to quit. It does the same when no owner has come within ten
seconds. The tool may have crashed before it could connect.

### Asking

One message is one line of JSON, in the form of
[JSON-RPC 2.0](https://www.jsonrpc.org/specification):

```json
{"jsonrpc":"2.0","id":7,"method":"ngin.step","params":{"frames":3}}
{"jsonrpc":"2.0","id":7,"result":{"data":{"frames":3,"ran":3}}}
```

The method is the name of the command, and the parameters are those that it has
[declared](commands.md#saying-what-a-command-is). A client that has said `json`
in its hello gets the values of an answer, as `data`. Any other gets its text,
as `output`. A command that has nothing to tell has neither. When it fails, the
number of the error says how: no such command, wrong values, not now, called
off. With it come the message that a person would get, and what the command has
to say besides. A scene that could not be loaded comes back with its reason as
the message, a code, and a list of what was wrong in it.

A client can send the next request before the last one is answered (W6). The
commands begin in this order. The answers come when each one is done.

`cmd.list` gives the names of all commands and what each does (W4). An agent
starts there. `cmd.describe` tells everything of the one that it wants to use:
what it takes, and what it gives. It is the same for variables: `cvar.list`, and
then `cvar.get`. So an agent reads little to find what it needs, and all about
that alone.

### Seeing and playing

A program that drives a game has to see what a person sees, and more. These are
commands like all others:

- **[`host.snapshot`](host.md#pictures-of-a-view)** gives the picture of a view,
  exactly as the renderer has drawn it, with nothing lying over it. With a mode,
  it gives the same frame as wires, as normals, as shadows, as depth. An agent
  can stop the harbour, and look at one frame in twenty ways. A person who has
  only the window cannot.
- **[`input.key`](host.md#keys-and-mouse-for-a-program)** and the commands for
  the mouse play the game with its real keys. They answer when the game has seen
  them, so the next picture shows what they have done.
- **`ngin.pause` and `ngin.step`** stop the time in between, for as long as the
  program has to think.

It does not have to find buttons on a picture and click on them. Every button of
the [debug UI](debug-ui.md) is a command.

### Following

Everything that is worth to be known is an event, from every part of the
program:

| Topic        | What it tells                                                    | From                |
| ------------ | ---------------------------------------------------------------- | ------------------- |
| `command`    | Which command has run, for whom, and how it ended                | Dispatcher          |
| `log`        | The lines of the log, and what scripts print                     | Log                 |
| `lifecycle`  | A game has begun, its scene is there or has failed, it is paused | [Player](player.md) |
| `diagnostic` | A mistake in a script, with file and line                        | Player              |
| `stats`      | Pictures a second                                                | Player              |
| `gpu_work`   | What the graphics card spends its time on                        | Player              |

**They are numbered across all topics, and carry the number of the frame.** So
one can see what came first: the click, or the error.

**They are kept, whether anybody listens or not** (W8). An agent does not sit
there and wait. It does something, thinks, and asks: what has happened since
number 5120? The last 4,096 are there. If it comes too late, it is told how many
are missing.

**What costs something to find out is only found out when somebody listens.** To
measure the graphics card takes time. So the player starts it when the first
client subscribes to `gpu_work`, and stops it when the last one leaves.

**When the application ends, it says goodbye.** What is still to be sent has
half a second to go out. Then a client knows that the application has ended, and
did not crash.

### Where it runs

The server has no thread. It is a [coroutine](../engine/coroutines.md) for each
connection, on the main thread, which does its work while the engine waits for
the next frame. So a request is read and checked between two frames, never
beside one. Without a client it costs nothing.

### Walk through: an agent looks for a mistake

```mermaid
sequenceDiagram
  participant agent as Agent
  participant server as Control server
  participant player as Player
  Note over agent: 1. starts the player,<br/>reads the file
  agent->>server: 2. hello, token
  agent->>server: 3. what can I do?
  server-->>agent: 4. the list
  agent->>server: 5. play
  server->>player: 6. command
  player-->>server: 7. scene is there
  server-->>agent: 8. playing, camera "quay"
  agent->>server: 9. pause, step 60
  server-->>agent: 10. 60 of 60 ran
  agent->>server: 11. since when I came?
  server-->>agent: 12. crane.lua, line 14
```

1. The player was started with `--control`. A moment later its file is there.
2. The token opens the door. In the answer is the number of the last event.
3. The agent has not seen this version of the player before.
4. It gets the commands with their schemas. "Play" takes a scene.
5. It plays the harbour in which the crane stops.
6. The scene is loaded. The picture goes on meanwhile.
7. The player says what has become of it.
8. This is the answer to step 5. There was no need to ask again and again.
9. The agent stops the harbour, and lets it go on for exactly one second.
10. Now this second is over.
11. It asks for everything since step 2.
12. Among the events is a mistake in a script, with file and line. The agent has
    what it was looking for, and nobody has touched the mouse.

**When it fails (W16).** In step 9, the agent has sent the number of frames as a
text. It is told: "frames: expected an integer". Nothing has happened to the
harbour. It corrects its request.

### What comes next

A program can see the picture, but not look behind it: which nodes there are,
what is drawn at a point, which values a script has. Not a command for each of
these is planned, but one for all: to send a script that looks around while the
game is paused. The [roadmap](../../ROADMAP.md#open-items-of-remote-control)
says what it takes.

## Decisions

| #     | Decision                                                | Why                                                                                          | Rejected                                                                                                                    |
| ----- | ------------------------------------------------------- | -------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| RC-D1 | Each command is a method of its own                     | Errors and schemas are per method, as JSON-RPC means it. No second envelope inside the first | One method "run", with the name as a parameter                                                                              |
| RC-D3 | A client that leaves does not end what it has started   | A load does not depend on who asked for it                                                   | End it. An agent whose connection breaks would lose its work                                                                |
| RC-D4 | A client may do all that a person at the console may    | The door is protected as a whole. A list of what is allowed would always lack what one needs | Mark each command that may be used from outside. In the first version nobody marked any, so nothing could be done           |
| W-D1  | JSON, one message a line, over a local socket           | Every language can do it in ten lines, and a person can read along                           | A pipe and messages of our own. This was the first version. Each side needed code for it, and only one client could connect |
| W-D2  | Only this computer, and a new secret for each run       | A web page or another user cannot get in                                                     | No secret, because it is only local. Each program that runs on the computer could then take over the game                   |
| W-D3  | Events are kept without a listener                      | Whoever drives the program is not always listening                                           | Send them only to who has subscribed. What happened while an agent was thinking would be lost                               |
| W-D4  | The description of the protocol is the list of commands | It cannot be out of date                                                                     | A document for programs. It would describe the version of last month                                                        |

## Limits

- **On one computer.** From another one it would need encryption, and somebody
  who looks after keys.
- **8 connections, and 1 MiB for a request.** More are refused, with a message.
- **Requests wait for frames.** A program that asks, waits and asks again gets
  as many answers in a second as there are frames. Who has much to ask sends it
  at once.
- **Lines of the log below "info"** are not events.

## Reference

The methods of the connection. All others are commands:

| Method            | Takes                                                                      | Gives                                                                                 |
| ----------------- | -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| `rpc.hello`       | `token`, `client` (a name), `owner`, `json`: answers have values, not text | `protocol`, `application`, `name`, `pid`, `owner`, `event_seq`: the last event so far |
| `rpc.subscribe`   | `topics`                                                                   | The topics that are now subscribed                                                    |
| `rpc.unsubscribe` | `topics`                                                                   | The topics that are left                                                              |
| `rpc.events`      | `since`, `topics`, `limit` (100 at first, 1,000 at most)                   | `events`, `next_seq`: the `since` to ask with next, `dropped`: how many are lost      |
| `rpc.cancel`      | `id` of an earlier request of this connection                              | `cancelled`                                                                           |

| Outcome                    | Number of the error                  |
| -------------------------- | ------------------------------------ |
| Not JSON                   | `-32700`                             |
| Not a request, or no hello | `-32600`                             |
| No such command            | `-32601`                             |
| Wrong values               | `-32602`, the message names them all |
| The command has failed     | `-32000`                             |
| It cannot run now          | `-32001`, the message is the reason  |
| Not allowed                | `-32002`                             |
| Called off                 | `-32003`                             |

An event is a message with the method `rpc.event` and `seq`, `frame`, `topic`
and `data`. What the data of each topic holds is said by whoever publishes it:
`command` and `log` in the README of
[Control](../../src/Oxygen/Control/README.md), the topics of the player in
[its schema](../../src/Oxygen/Player/Schemas/oxygen.player-protocol.schema.json).

The files are in `%LOCALAPPDATA%\Oxygen\control`, or in `Oxygen/control` below
`$XDG_RUNTIME_DIR`. `--control` takes a port, 0 lets the system choose one, and
`--control-name` gives the name.
