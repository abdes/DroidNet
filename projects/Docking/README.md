# Docking

Docking arranges the panels of a WinUI 3 application around its document, as
development tools and image editors do. Panels stand at the edges, beside and
above each other, or share a place as tabs. Whoever uses the application drags
tabs, moves docks by pointing at a place and choosing a side, lets panels float,
minimizes them to an edge and closes them. It is for applications with one
document area and several tools around it.

## Use it

A `Docker` holds the arrangement, and a `DockingHost` is the place where it is
shown. This one shows it in a control of the application. It has a document in
the middle, a panel on the left, and one below it that starts minimized:

```csharp
var docker = new Docker(new FixedDockingHost(content => this.WorkspaceContent = content));
docker.Dock(docker.CreateDock<CenterDock>(), new Anchor(AnchorPosition.Center));

docker.Dock(MakeDock("Files"), new AnchorLeft());
docker.Dock(MakeDock("Output"), new AnchorBottom(), minimized: true);

ToolDock MakeDock(string id)
{
    var panel = docker.CreateDockable<Dockable>(id);
    panel.ViewModel = viewModels[id];
    panel.PreferredWidth = new Width(300);

    var dock = docker.CreateDock<ToolDock>();
    dock.AdoptDockable(panel);
    return dock;
}
```

A layout engine turns the arrangement into controls. Build it again whenever the
arrangement changes. A new size alone needs no new layout:

```csharp
var layout = new GridFlowLayout(new DockViewFactory(resolver));
Show();
docker.LayoutChanged += (_, args) =>
{
    if (args.Reason is LayoutChangeReason.Docking)
    {
        Show();
    }
};

void Show()
{
    docker.Layout(layout);
}
```

`DockViewFactory` is yours: it implements `IDockViewFactory` and gives a view
for each dock, your own for the `CenterDock` and a `DockPanel` for the others.

The controls need their styles. Merge them into the resources of the
application:

```xml
<ResourceDictionary Source="ms-appx:///DroidNet.Docking/Themes/Generic.xaml" />
```

They have the colors of the docks too. When your view of the document uses
`DockContentBrush`, `DockOutlineBrush` and `DockCornerRadius`, it looks as if it
belonged to them.

The [demo application](samples/DemoApp) is this example in full. Open
`Docking.sln` and run it.

## How it works

| Type             | Is                                                                           |
| ---------------- | ---------------------------------------------------------------------------- |
| `Dockable`       | A panel: an id, a title, a view model and the size it prefers                |
| `ToolDock`       | A place for one panel, or for several as tabs                                |
| `CenterDock`     | The place of the document. It cannot be closed, minimized or moved           |
| `Anchor`         | Where to dock: an edge, a side of another panel, or `With` it, as a tab      |
| `Docker`         | The arrangement, and every operation on it                                   |
| `GridFlowLayout` | The controls: grids inside grids, with splitters between the docks           |
| `IDockingHost`   | The place where docks are shown: a window, or a panel of another application |

- **All state belongs to one `Docker`.** It makes and finds its docks and
  panels, and only its own panels offer choices while one is moved. Two windows
  can have a `Docker` each, with panels of the same ids.
- **The arrangement is a tree.** The document is in the center, the edges are
  around it, and docks stand in rows and columns on the edges. `Docker` removes
  what is empty and merges what became simple.
- **A panel keeps its place** while it is minimized, floating or closed.
  `docker.ShowAsync(panel)` brings it back, also when it was closed and made
  again with the same id. One that was closed while it floated floats again.
- **A panel keeps its view** in every dock and every host. Closing the panel
  releases it.
- **The arrangement can be saved.** `DescribeLayout` gives plain data, and
  `RestoreLayoutAsync` brings it back.
- **Sizes** are those of WinUI's grids: pixels, `auto`, or a share such as `2*`.
  The document takes what is left.

## Where to go next

- [The design](docs/design.md) says what people can do with panels, why sides
  are chosen and tabs are dragged, and what a host has to do.
- [The mockup](docs/mockups/docking.html) lets you try all of it in a browser.
- [Aura.Docking](../Aura/Docking/README.md) has the host for windows: with it,
  tabs are dragged and panels float. `FixedDockingHost` does neither.
