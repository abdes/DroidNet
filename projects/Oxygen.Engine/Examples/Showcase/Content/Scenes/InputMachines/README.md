# Input machines

Ten machines, one for each kind of
[trigger](../../../../../src/Oxygen/Input/Docs/Triggers), and a rover. Each
machine moves as its trigger works, so that one sees the difference between
them. From the examples project root (see the
[content workflow](../../../README.md)):

```powershell
Examples/RenderScene/Tools/cook InputMachines
Examples/RenderScene/Tools/play InputMachines
```

The [InputSystem example](../../../../InputSystem/README.md) plays it too, and
shows beside it what becomes of each key.

## The machines

| Key       | Trigger          | What to see                                                               |
| --------- | ---------------- | ------------------------------------------------------------------------- |
| 1         | Pressed          | The ball jumps once, however long the key is held                         |
| 2         | Released         | The key presses the spring down, and it fires when the key is let go      |
| 3         | Down             | The fan is driven for as long as the key is held                          |
| 4         | Hold             | The door opens after a second. Let go too early, and the gauge falls back |
| 5         | Hold and release | The rocket flies when the key is let go, higher the longer it was held    |
| 6         | Pulse            | A beat and a ring at each interval                                        |
| 7         | Tap              | A quick press switches the lamp. A slow one shakes it                     |
| Shift + 8 | Chord            | The halves are one while both keys are held, in any order                 |
| 9, 0      | Chain            | Hold 9 until the bow is drawn, then press 0: one arrow for each draw      |
| J K L     | Combo            | Each step adds a block, and the last one makes them fly                   |

The lamp of each machine says what has just become of its action: yellow is
ongoing, blue triggered, green completed and red canceled.

A chord and a chain both look at another action. The chord asks whether it is
**going on**, and stays open for as long. The chain asks whether it has
**succeeded**, and is used up by one press. So an arrow cannot be shot before
the bow is drawn, and the next one needs another draw.

## The rover

**Tab** gets in, and switches on another set of keys, above that of the
machines:

- **W A S D** drives, **Q** and **E** turn, **Space** brakes. The brake blocks
  the driving: it is a chord that is a blocker.
- **1** is now the headlight, and no longer the ball. A set takes only the keys
  that it uses, so the other machines still work.
- **Tab** gets out. It is another action in each set. Who keeps it pressed does
  not switch back and forth.
- The plate beside it shows two actions with the same keys. The blue dot adds
  them up, so W and S cancel out. The yellow one takes the strongest alone.

## How it is made

`Tools/Generators/generate_input_machines.py` writes the scene, the materials,
the signs, the input file and the manifest. Change it, and not the files that it
writes. The scripts are written by hand, one for each machine.
