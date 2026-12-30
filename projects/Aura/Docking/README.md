# Aura.Docking

Aura.Docking puts [Docking](../../Docking/README.md) into the windows of
[Aura](../README.md). Panels are dragged as document tabs are, and float in tool
windows that belong to the main one. It is for applications that use both.

## Use it

Register it beside Aura, with Aura's drag services:

```csharp
container
    .WithAura(options => options.WithDrag())
    .WithSpatialMapping()
    .WithAuraDocking();
```

Make one host for each docker. The first argument tells in which window it is,
the second shows the docks there:

```csharp
var host = hosts.CreateMainHost(() => window.AppWindow.Id, content => this.WorkspaceContent = content);
var docker = new Docker(host);
```

Aura's services for the background and the theme give floating windows the same
as the main one. Register them with `WithBackdropService()` and
`WithThemeModeService()`, and resolve them before the first window. Nothing
creates them otherwise.

Everything else is done with the docker. When no window can be made for a panel,
the host raises `WindowFailed`, and the panel stays where it is.

## How it works

- **Tabs** are those of Aura. Each docker has a drag coordinator of its own, so
  its tabs never enter the tabs of documents or of another docker.
- **The dock draws the shape of a tab.** The strips show names only
  (`TabLook.Plain`), and tell the dock where the selected one is. Tabs without
  room are in a list (`TabOverflow.List`).
- **A floating dock** is in a `ToolWindow`, whose one bar is that of the dock.
  The window goes with its last panel. Esc does not close it, because people
  press it for many reasons in a panel.
- **Where a window was** is the text of Aura's window manager. A window whose
  display is gone opens over the main one.

The [design of docking](../../Docking/docs/design.md#auras-host) says why this
is a project of its own.
