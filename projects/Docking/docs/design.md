# Docking

- **Purpose:** How panels are arranged around a document, moved, put away and
  brought back.
- **Status:** Built. The applications that use docking change to it next:
  [DK-01](../../../ROADMAP.md#dk-01).
- **Reviewed:** Not yet

An application has a document in the middle and panels around it. Whoever uses
it arranges the panels once or twice, gets used to that, and does not want it to
change. So docking has two simple ways and no more: a tab is dragged to other
tabs, or out of them to float; and where a dock stands is chosen, by pointing at
a place and a side of it. One idea carries the design: every panel has one
place, and keeps it while it is minimized, floating or closed. Bringing a panel
back and saving the arrangement both follow from it. Docking knows neither
windows nor dragging. It lives in a `DockingHost`, which has both and tells it
where a panel ended. With Aura's host, panels are dragged as documents are.

[Why](#1-why) · [What happens](#2-what-happens) · [Today](#3-today) ·
[The idea](#4-the-idea) · [Terms](#5-terms) · [Design](#6-design) ·
[Decisions](#7-decisions) · [Limits](#8-limits) · [Proof](#9-proof) ·
[Impact](#10-impact) · [Reference](#11-reference)

## 1. Why

Somebody opens a log viewer. On the left are the files. Below the document are
Output, Errors and History, in one place, as tabs. They have a second display
and want Output there, large, while Errors stays where it is. On a journey they
have only the laptop, and Output should be back between the others.

In Visual Studio they would drag, and while they do, a map of drop targets
covers the window: five on each dock and four on the window. A slip of the hand
splits a dock that nobody wanted to split. All of this for something that is
done once a month. Visual Studio Code goes to the other end: a side bar, a
second one, a panel below, and little else. It cannot be broken, and it cannot
be fitted to a task.

Docking takes the middle. Every arrangement is possible, and none happens by
accident: a drag never changes where docks stand.

And docking is not always a window's. A designer has a tool with a document and
panels of its own, and it lives in one panel of a larger application. What
floats there is a box over that panel, not a window.

In scope: what is docked where, tabs, sizes, minimizing, floating, closing and
showing again, moving with mouse and keyboard, and a description of the whole
that can be saved. Not in scope: what is in a panel; where and when an
application saves the description; and how windows and dragging work, which is
the host's, and for most applications [Aura's](../../Aura/README.md).

## 2. What happens

The [mockup](mockups/docking.html) works and has a button for each situation
that shows something.

| #   | Situation                        | What the person does and sees                                                                                                                                                                                                                                       |
| --- | -------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | Move a panel                     | They press Move on Outline. It is marked. They point at Details, and choose left, right, above, below, or the middle to become a tab there. On Outline itself, the arrows lead to the edges of the window.                                                          |
| S2  | Move one of three                | Output, Errors and History share a place. Move takes the one that shows, and marks its tab. A box on the panel, All 3 tabs, takes the others too. It is not checked.                                                                                                |
| S3  | Float                            | They drag the tab Output out of the tabs, as they drag a document. It is under the mouse with a picture of the panel, and where they drop it, it is in a window of its own. This goes to any display, stays above the main window, and is minimized with it.        |
| S4  | Put back                         | They press Put back in that window. Output is between the other tabs again, exactly where it was.                                                                                                                                                                   |
| S5  | Minimize                         | They press Minimize. The dock gives its space to the document, and its panels wait as names at that edge. A click on Errors shows the dock again, with Errors in front.                                                                                             |
| S6  | Close, and show again            | They close Errors. The other two stay. Later the application shows it again, and it is between Output and History.                                                                                                                                                  |
| S7  | Many on one edge                 | Panels stand beside each other and above each other on one edge. A new one goes next to the document.                                                                                                                                                               |
| S8  | Start the application again      | Everything is as it was: places, sizes, tabs, what is minimized and what floats where.                                                                                                                                                                              |
| S9  | The neighbors have moved         | Output floats, and they move Errors and History to the right. They put Output back, and it stands alone at the bottom: that was its place, not "beside Errors".                                                                                                     |
| S10 | A saved panel no longer exists   | An extension is gone, and with it its panel. Its place goes, the neighbors take the room, and everything else is as saved.                                                                                                                                          |
| S11 | The second display is gone       | The floating window opens over the main window, in its size. So it does when the display says that it is switched off. When it does not say so, Alt+Shift+Enter puts all floating panels back.                                                                      |
| S12 | They change their mind           | Esc, while a tab is dragged or a panel is moved, or Move again. Nothing has changed.                                                                                                                                                                                |
| S13 | No window can be opened          | Output stays where it was. The application says why.                                                                                                                                                                                                                |
| S14 | No mouse                         | They go to Move with Tab and press Enter. The arrow keys go from dock to dock, the keys H, J, K, L and O choose a side or the middle, F floats, T takes one or all, and Esc ends it. The dock in use has [shortcuts](#the-shortcuts-of-the-dock-in-use) of its own. |
| S15 | Drag along the tabs              | They drag Errors before Output. The order changes, and nothing else.                                                                                                                                                                                                |
| S16 | Drag to the tabs of another dock | They drag a tab to the tabs of any dock, in the main window or in a floating one. A mark shows where it goes, and it becomes a tab there.                                                                                                                           |
| S17 | Docking inside a panel           | The whole arrangement lives in one panel of another application. They drag a tab out, and it is in a box over that panel. The panels of the application around it and those inside never mix.                                                                       |
| S18 | A place that can only dock       | The application shows docks where nothing can float. Tabs switch, and do not move under the mouse. Move offers sides, edges and the middle, and F does nothing. A saved layout with floating panels opens with each of them in its place.                           |
| S19 | Close a floating panel           | They close Output while it floats on the second display. Later the application shows it again, and it floats there, in the same size.                                                                                                                               |

Move and Close are about a panel, so they take the one that shows. With Shift
they take all the tabs: Close closes them, and Move begins with the box for all
of them checked. Minimize is about space, so it takes the whole dock.

**A tab is an invitation to drag.** People see a tab and expect it, because
documents have taught them. So where tabs can be dragged, all of them can, in
the main window and in every floating one. Where they cannot (S18), they do not
look or behave as if they could.

## 3. Today

What works and stays:

- [`Docker`](../src/Workspace/Docker.cs) holds the arrangement as a tree and
  keeps it small: it merges and removes what is no longer needed
  ([Docker.Optimizer.cs](../src/Workspace/Docker.Optimizer.cs)).
- [`DockPanel`](../src/Controls/DockPanel.xaml.cs) shows a dock: its tabs, the
  buttons Move, Minimize and Close, and the choices while something is moved.
- [`GridFlowLayout`](../src/Layouts/GridFlow/GridFlowLayout.cs) turns the tree
  into nested grids with splitters. It keeps the view of a dock when the grids
  are built again, so no panel starts anew.
- Aura drags the tabs of documents: along a tab strip, out of it, and into that
  of another window ([its design](../../Aura/src/Drag/README.md)). A
  [`TabStrip`](../../Aura/src/Controls/Tabs/TabStrip.cs) reports what happened:
  chosen, dropped at an index, torn out at a point. It takes part in the drags
  of the [coordinator](../../Aura/src/Drag/TabDragCoordinator.cs) that it was
  given, and in no others.
- Documents show how to keep such things apart. What can happen to a document is
  said by [`IDocumentTabSource`](../../Documents/src/IDocumentTabSource.cs), in
  a project that does not know Aura. Aura connects a strip to it
  ([DocumentTabPresenter.cs](../../Aura/src/Documents/DocumentTabPresenter.cs)),
  makes a window for a tab that was torn out, and then says in which window the
  document is.
- Aura has [tool windows](../../Aura/README.md#tool-windows) that belong to a
  window. Docking was made before they were. Aura's window manager gives
  [where a window is](../../Aura/src/Windowing/IWindowManagerService.cs) as a
  text, and takes it back.
- Docking mentions no window anywhere. What it needs from outside it says
  itself, as with [`IDockViewFactory`](../src/Layouts/IDockViewFactory.cs),
  which an application implements.
- Docking to an edge, beside a dock and as a tab, and minimizing, work with the
  mouse. All state belongs to one `Docker`, so two windows can have the same
  panels.

What was missing or wrong before, and led to this design:

| Fact                                                                                                                                                                                        | Where                                                                                       | Situation    |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- | ------------ |
| `FloatDock` only marks a dock, and only one that is minimized. Nothing opens. The marked dock is drawn in its place and in the tray at the same time.                                       | [Docker.cs](../src/Workspace/Docker.cs#L267), [its layout](../src/Workspace/Docker.cs#L611) | S3, S4       |
| Move and Close take the whole dock with all of its tabs. No operation takes one panel out.                                                                                                  | [DockPanelViewModel.cs](../src/Controls/DockPanelViewModel.cs#L296)                         | S2, S6       |
| A panel docked left of or above another one goes one place too far, when that one is not the first in its row: X left of B in A, B gives X, A, B.                                           | [LayoutDockGroup.cs](../src/Workspace/LayoutDockGroup.cs#L134)                              | S1, S7       |
| A dock that is added to an edge with rows and columns can stand beside the last of them only. With A and C above B on the left, a new one lands right of B, under C.                        | [DockingTreeNode.cs](../src/Workspace/DockingTreeNode.cs), `AddChildRight`                  | S7           |
| The tabs of a dock only react to a click. They cannot be dragged, nor put in another order.                                                                                                 | [DockableTabsBar.cs](../src/Controls/DockableTabsBar.cs)                                    | S3, S15, S16 |
| Docking has no word for the place it lives in. The application takes the finished grid and shows it somewhere, so there is nobody to ask for a floating place, and nobody to report a drag. | [GridFlowLayout.cs](../src/Layouts/GridFlow/GridFlowLayout.cs), `CurrentGrid`               | S3, S16, S17 |
| A click on a name at the edge shows the dock, but with the tab that was in front before, not with the one that was clicked.                                                                 | [DockTrayViewModel.cs](../src/Controls/DockTrayViewModel.cs#L85)                            | S5           |
| The keys H to O choose a side only on the dock under the mouse. Nothing goes from dock to dock without one.                                                                                 | [DockPanel.xaml.cs](../src/Controls/DockPanel.xaml.cs#L89)                                  | S14          |
| The choices have no names for a screen reader, and their colors are fixed: red and sky blue in every theme.                                                                                 | [DockPanel.xaml](../src/Controls/DockPanel.xaml#L184)                                       | S1, S14      |
| A closed panel leaves nothing behind. To show it where it was, each application has to remember it.                                                                                         | [Docker.cs](../src/Workspace/Docker.cs)                                                     | S6           |
| The arrangement cannot be asked for. An application can only collect the anchors that the docks were given, and [they do not describe it](#why-not-anchors).                                | [IDock.cs](../src/IDock.cs), [Anchor.cs](../src/Anchor.cs)                                  | S8, S9       |

## 4. The idea

**Every panel has one place in the arrangement, and keeps it while it is not
shown there.**

A minimized dock works so already: it stays in the tree and is only not drawn. A
floating or closed panel does the same.

```mermaid
flowchart LR
  window["Output in<br/>its window"] -.->|keeps| output
  subgraph dock["The dock below the document"]
    output["Place of Output<br/>not drawn"] --- errors["Errors"]
    errors --- history["History"]
  end
```

From this follows:

- Putting back needs no memory. The place is still there, between the same
  neighbors, with its size.
- It does not matter what happens meanwhile. When the neighbors go, the place
  stays.
- A saved layout is a description of the places, and of who is away from theirs.
  It is what one sees, written down.
- Only moving gives a panel another place.
- Floating is no special case. A panel that floats is shown by another host than
  the main one, and its place waits.

## 5. Terms

- A **panel** is a tool with a name and a view, such as Output. In the code it
  is a `Dockable`. Its id is unique in the application and never changes.
- The **document** is the middle. It has no place to give away: it is always
  there, takes the room that is left, and never moves.
- A **dock** is a place for one panel or for several, which then are its
  **tabs**. One of them **shows**.
- An **edge** is one of the four sides of the document. Docks stand on it beside
  each other in **rows**, and above each other in **columns**.
- The **place** of a panel is its position among the tabs of a dock. A dock
  without any panel left to show takes no room, and is still there.
- A panel is **docked** when it shows in its place, **minimized** when its dock
  waits as names at the edge, **floating** when another host than the main one
  shows it, and **closed** when it is nowhere.
- **Moving** starts with Move and ends with a choice or with Esc. Meanwhile one
  dock is **aimed at**, and it alone offers the choices.
- **Dragging** starts at a tab and ends where it is dropped, or with Esc.
- A **`DockingHost`** is what docks are shown in: a window, or a panel of
  another application. Each arrangement has one **main host**, with the document
  and the edges. Every other host is a **floating** one and shows one dock. It
  is made by a host and goes with its last panel.
- The **end of a drag** is what a host reports: the panel, the host it is in
  now, and there the dock and the position among its tabs.
- A **layout** is the description of all of it.

Where this document says window, it means what Aura's host shows. In a panel it
is a box.

```mermaid
stateDiagram-v2
  [*] --> Docked: show
  Docked --> Minimized: Minimize
  Minimized --> Docked: a click on its name
  Docked --> Floating: drag out
  Floating --> Docked: Put back
  Docked --> Closed: Close
  Floating --> Closed: Close
  Minimized --> Closed: Close
  Closed --> Docked: show
  Closed --> Floating: show, when it was closed there
```

Every arrow keeps the place. Moving, and dragging to other tabs of the main
host, are not in the picture, because they give the panel another place.

## 6. Design

### The parts

| Part               | Lives in     | Decides                                                                    | Refuses to                                      |
| ------------------ | ------------ | -------------------------------------------------------------------------- | ----------------------------------------------- |
| `Docker`           | Docking      | Which place each panel has, its state, and what the end of a drag means    | Know controls, windows, files or the mouse      |
| `DockPanel`        | Docking      | What a dock looks like around its tabs, and which choices it offers        | Change the arrangement itself: it asks `Docker` |
| `DockTray`         | Docking      | How the names at an edge look                                              | Change the arrangement                          |
| `GridFlowLayout`   | Docking      | Which grids show the arrangement, and which host shows which part of it    | Know what kind of host it is                    |
| `DockingLayout`    | Docking      | What a layout says                                                         | Know a file format                              |
| `IDockingHost`     | Docking      | What docking needs of the place it lives in                                | Say how a host does it                          |
| `FixedDockingHost` | Docking      | How docks are shown where nothing is dragged and nothing floats            | Know more than the control it was given         |
| `AuraDockingHost`  | Aura.Docking | How a window shows docks, how a tab travels, and what a floating window is | Give a drag a meaning                           |

```mermaid
flowchart LR
  app["Application"] --> adapter["Aura.Docking"]
  app --> docking["Docking"]
  adapter --> docking
  adapter --> aura["Aura"]
```

Docking does not know Aura. `Aura.Docking` belongs to the group of Aura, but
Aura itself does not know it, nor Docking. An application that has both takes
the finished host from `Aura.Docking` and writes none itself.

### The host

A `DockingHost` is where docks live. It owns everything between the mouse and
the arrangement: the tabs and their look, the drag with its pictures, and the
windows or boxes. Docking asks four things of it and is told three:

|       | What                                                                  | Promise                                                                                                   |
| ----- | --------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| Asked | Show this content                                                     | It is shown, instead of what was there. The view is not made anew                                         |
| Asked | Give the tabs for this dock                                           | They show the panels of the dock, in its order, follow it when it changes, and say where the shown tab is |
| Asked | Make another host                                                     | A new, empty one, at the position that is given or where the host thinks best. Nothing when it cannot     |
| Asked | Close                                                                 | It is gone, and tells nothing                                                                             |
| Tells | A drag has ended: this panel, in this host, at this dock and position | Once, at the end. Nothing after Esc, or when nothing came of it                                           |
| Tells | I am in another place                                                 | When a person has moved it or changed its size, once it rests                                             |
| Tells | The person has closed me                                              | Only when a person closed this host alone. Not when it goes with its main host                            |

- **The host tells the end, and only the end.** How a tab travels, over which
  windows, and what is drawn under the mouse never reaches Docking.
- **A drag ends in a host.** When a tab is dropped where no host is, its own
  host makes another one first, and then says that the panel is there. So
  Docking has no case for "dropped outside".
- **A host belongs to one `Docker`,** and so do those it makes. A tab enters
  only hosts of its own `Docker`: not the tabs of documents, and not another
  docking that lives in one of the panels (S17).
- **Positions are the host's own.** A host says where it is as a text, and
  understands it when it gets it back. Docking keeps the text and never reads
  it. A window means a display, a panel means a corner of itself.
- **A host can say that it makes no others.** Then nothing floats, F is not
  offered, and its tabs are not torn out (S18).

#### Aura's host

`AuraDockingHost` shows its content in a window that Aura manages. For the tabs
of each dock it takes a `TabStrip` of Aura and connects it to the dock, as
Aura's presenter does for documents. Another host is a
[tool window](../../Aura/README.md#tool-windows) that belongs to the main one.

All strips of one `Docker` share a coordinator that no other strip has. This
alone keeps panels out of the documents.

A document leaves its window in the model as soon as its tab leaves the strip,
and comes back when the drag fails. A panel does not: only its tab is gone from
the strip, and after Esc the strip shows again what the dock says.

### The arrangement

`Docker` is on the UI thread, as everything here. It is made for one main host.
Its promises:

- **Each panel has one place.** After every operation each known panel is in
  exactly one dock, whatever its state.
- **An operation is whole or not at all.** One that fails leaves the arrangement
  as it was, and its caller learns it. The person sees one change of the
  picture, not its steps.
- **Neighbors do not move.** Taking a panel away gives its room to those beside
  it. The order of the others never changes.
- **What is empty for good goes.** A dock goes when no panel has a place in it
  any more, and a row of one is no row.

The tree has the document in the center and the edges around it. The edge that
was used first is the outermost: it runs along the whole window, and one that is
used later stands between it and the document. On an edge, a new dock stands
next to the document, along the whole edge. A dock beside another one splits the
room of that one in half.

### The look of a dock

A window can have ten docks, so what each of them draws for itself is seen ten
times. The model is Visual Studio, whose docks people look at all day without
noticing them.

- **A dock is one shape.** One line goes around the content and around the tab
  of the panel that shows, so that the tab is a part of what it names.
  `DockPanel` draws the line, because a line in two parts would break where they
  meet. The host says where the tab is, and its tabs are only names.
- **The whole line has the accent color in the dock that is in use**, and is
  gray in the others. `Docker` knows [which one it is](#the-dock-in-use).
- **One panel has no tab.** Its name is a title, and can be dragged as a tab
  can.
- **Between docks is only room**, 6 pixels, as at the edges of the window. A
  thin line shows there under the mouse, where a size can be dragged.
- **The title bar is 26 pixels high.** The tabs are on its left, the buttons on
  its right. The panel that shows has its whole name there. With little room the
  other names get shorter, the longest first, as long as five letters can be
  read. The tabs that still do not fit leave the row, the last one first, and a
  small button after the others lists them. Whoever chooses one there sees its
  panel, and its tab is back at its own place. Tabs do not scroll, because an
  arrow would lie on the names.
- **The buttons show on the dock in use**: the one under the mouse, the one in
  use, and the one that is moved. Their room stays, so nothing moves when they
  come. A floating dock always has them, because they are those of its window.
- **The colors are close to each other**: the row of tabs, the content, the
  line. An application can use them for its document, which then belongs to the
  picture ([DockColors.xaml](../src/Styles/DockColors.xaml)).

The names of minimized panels are plain text with a line beside them, on the
side of the window's edge. It is gray, and has the accent color under the mouse.

While panels are moved, two docks stand out: the one that they are in, in the
accent color, and the one that is aimed at, in the color of the text. Dropping a
tab ends the move: whoever drags has given up choosing.

### The dock in use

People work in one dock at a time, in whatever window it is. `Docker` holds
which one, as it holds everything else about the arrangement:

- **A press or a key in a dock** makes it the one in use, and so does taking its
  window. In the document it is the document, and then no dock has the accent
  line.
- **What is shown, moved, dropped, floated or put back** is in use afterwards,
  because people look there next.
- **It stays** until another one is used, or until it is minimized or gone. Then
  there is none.

The keyboard focus would be the obvious way to know it, and is the wrong one.
WinUI moves the focus on its own whenever a view leaves its place, which happens
in every layout, and gives it to whatever comes next.

### Moving

`Docker` knows who is moved and which dock is aimed at, so that all docks agree.
The mouse aims by pointing, the arrow keys aim at the nearest dock in their
direction, and a mouse that rests does not take the aim back.

The marked dock itself offers what concerns the whole window: the four edges.
When it has several tabs, a box takes all of them. The choices lie lightly over
the panel, which can still be seen, and the tabs that are moved are marked.
Every other dock offers its four sides and its middle. The document offers
nothing: "beside the document" is an edge.

A floating panel is moved in the same way, with the choices in the main window.
A floating window has no sides to choose, because it holds one dock. Others
become tabs in it by dragging.

The keyboard cannot drag, so F floats while a panel is moved, and O makes it a
tab.

### Shortcuts

Switching tabs, floating, putting back and closing have
[keys](#the-shortcuts-of-the-dock-in-use). They are for the dock in use, in
whatever window it is, and need no focus in its tabs. When the document is in
use, docking has none of them, so its tabs can have the same. A panel that uses
one of the keys itself keeps it.

One key works in every window: it puts all floating panels back. A window can be
where nobody sees it, and Windows does not say so: a display that is switched
off is there as before. Aura asks the display itself after it opened a window
again, and moves the window when the display says that it is off. But not every
display answers, and one can be switched off later.

### Dragging a tab

The host does the dragging and reports the end: the panel, the final host, and
there the dock and the position. The host alone is enough when it is new. What
it means is decided by `Docker`, in one operation, `Attach`:

| Dropped                          | The end that is reported                 | Then                                                           |
| -------------------------------- | ---------------------------------------- | -------------------------------------------------------------- |
| Among its own tabs               | The same host and dock, another position | The order changes. In the main host, the place changes with it |
| On the tabs of another dock      | The main host, that dock                 | Its place is there now                                         |
| On the tabs of a floating window | That host, its dock                      | It floats there. Its place stays where it is, in the main host |
| Anywhere else                    | A new host                               | It floats there. Its place stays                               |
| Not at all: Esc, or a fault      | Nothing                                  | Nothing has changed                                            |

- **The arrangement changes when the tab is dropped, not before.** While it is
  under the mouse, its tab is gone from the strip, and the docks stand still.
  Nothing jumps, and Esc has nothing to undo.
- **A position is one among the tabs that show.** Panels that are away have a
  place between them. The dropped one gets its place directly before the tab
  that it was dropped in front of, or after the last.
- **`Docker` can refuse**: a panel or a host that is not its own, a dock that is
  not in that host, or a dock with the document. Then nothing has changed, the
  strips show again what the docks say, and a host that was made for the drag is
  closed.
- **One panel is dragged, never a whole dock.** All of them are taken with Move,
  or one after the other.

### Floating

A panel floats when its final host is not the main one. After a drag that host
is there already:

```mermaid
sequenceDiagram
  actor person as Person
  participant main as Main host
  participant docker as Docker
  participant engine as GridFlowLayout
  participant other as New host
  person->>main: drags Output out and drops it
  main->>other: made at this point
  main->>docker: Output is in the new host
  docker->>engine: lay out again
  engine->>main: the rest
  engine->>other: Output
```

Without a drag, with F or from a saved layout, `Docker` asks the main host for
another one first, and goes on in the same way. It changes nothing until the
host is there, because making a window takes time. When the panel has been
closed meanwhile, the new host is closed too.

- **The view moves with the panel** and is not made again, so it keeps its
  scroll position and what was typed. WinUI allows it between windows of one
  thread, and its own
  [tabs do the same](https://learn.microsoft.com/windows/apps/develop/ui/controls/tab-view#tab-tear-out).
- **The window has one bar, and it is the dock's**: the tabs, then room to move
  the window, then Move, Put back and Close. It cannot get narrower than these
  need, with the longest name of its tabs and the button that lists the others.
  Close takes the panel that shows, as in every dock. A second button for the
  whole window would look the same and do something else. There is no other
  title, because the tabs say what is in the window. A host goes with its last
  panel: `Docker` closes it.
- **The dock fills the window, whose border is its line**, as in Visual Studio.
  The line goes from one side of the window to the other, around the tab of the
  panel that shows. There is room only around the tabs, 6 pixels, and the
  content reaches the border. With one panel there is a title and the border,
  and no line inside.
- **Put back** sends every panel of the host to its own place, also when these
  are far from each other.
- **Where it was**, the host says in its own words. The layout keeps them and
  gives them back. A host of another kind may not understand them: then the
  panel floats where that host thinks best.
- **When the main host closes**, the application asks for the layout first. The
  floating ones go with it. They do not tell `Docker` that a person closed them,
  so no panel counts as closed.

When a host cannot be made (S13), nothing is reported and nothing has changed.
The host tells the application why, because the application chose the host.
Docking only learns that there is none.

### Closing and showing again

Closing a panel releases its view and its `Dockable`. The place keeps its id.
When the application makes a panel with this id again and shows it, `Docker`
finds the place. A panel that never had one gets the place the application asks
for, or the left edge.

**A panel comes back as it was closed.** One that was closed while it floated
floats again, in the same window or in a new one where that window was, among
the same tabs. The first panel that comes back brings the window, and the others
come back into it. When no window can be made, the panel is docked in its place.
Making a window takes time, so showing a panel is asynchronous. A panel that was
put back before it was closed is docked again, because that is how it was.

### Saving and restoring

`Docker` describes itself as a [`DockingLayout`](#the-layout): plain data
without a view, a host or a `Dockable`. An application writes it in any format
it likes, whenever `LayoutChanged` tells it that something is different. That
includes a floating host that was moved.

Restoring takes such a description and a function that makes a panel from its
id. It promises:

- The arrangement afterwards is the one that was described, whatever was there
  before.
- A panel that the `Docker` already has is moved, not made again. So an
  application can change from one layout to another, and the panels keep what
  they show.
- A panel that cannot be made loses its place, and nothing else changes (S10).
- A panel that floated is docked in its place when the host makes no others
  (S18).
- The hosts are made first. Then the arrangement changes at once.
- A host that shows one of the panels already stays, and is moved to its place
  in the layout. To make its window again would take half a second, and people
  would see it.
- No host takes the focus.
- A panel that is there and that the layout does not name is closed.
- A description that contradicts itself, for example with one panel in two
  places, is refused as a whole, before anything has changed.

#### Why not anchors

A dock gets an anchor when it is docked: left of Files, or at the bottom. It
looks as if the anchors of all docks described the arrangement. They do not:

- **They do not say in which order.** "B right of A" and "X below A" give two
  pictures. When B comes first, X is below A only, and B reaches all the way
  down. When X comes first, B stands beside A only, and X lies below both.
- **They get old.** Output was docked right of Errors. When Errors moves away,
  the anchor of Output moves with it, and Output itself has not moved.

An anchor says how to dock something now. The layout says where it is.

## 7. Decisions

| #   | Decision                                                                               | Reason                                                                                                                                                                                                                           | Rejected                                                                                                                                                                                                                                                |
| --- | -------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Tabs are dragged to tabs. Sides are chosen                                             | Everybody drags tabs, and a drop there does little: another order, another group, a window. A drop that splits docks does much, and is easy to miss.                                                                             | Drop targets for sides and edges, as in Visual Studio. No dragging at all: then a tab promises what it does not do, and documents behave differently.                                                                                                   |
| D2  | Any arrangement is possible                                                            | A task decides what must be seen together.                                                                                                                                                                                       | Fixed areas, as in Visual Studio Code. Simple, but Errors and Output cannot be seen side by side below the document and beside a list.                                                                                                                  |
| D3  | A panel keeps its place while it is away                                               | One rule for minimized, floating and closed. Nothing to remember, nothing that gets old.                                                                                                                                         | A list of last positions, relative to neighbors. It is wrong as soon as a neighbor has moved (S9), and each application would write it again.                                                                                                           |
| D4  | Move and Close take one panel, and all with Shift. Minimize takes the whole dock       | Three panels share a place because there is one place, not because they belong together. Space, however, belongs to the dock.                                                                                                    | All buttons take the dock, as today. Closing Errors would close Output too.                                                                                                                                                                             |
| D5  | One panel is moved, and a box takes all of them. Shift on Move checks it at once       | One is what people mean nearly always. The box can be seen where it matters, and needs no answer.                                                                                                                                | A choice between two buttons: it asks a question each time. A second button, or a menu on each tab: more to learn, for the rare case.                                                                                                                   |
| D6  | Docking says what it needs of a `DockingHost`, and knows neither windows nor dragging  | Where docks live is not a matter of docking: a window, or a panel in another application. What a drag means is, and it can be proven without either. Docking already asks for its views in this way, and Aura for its documents. | Docking uses Aura's windows and tabs directly. It is less code, and every application here has Aura. But then docking exists only in windows, screen coordinates and Aura's drag code get into the arrangement, and nothing is proven without a window. |
| D7  | A floating window holds one dock                                                       | It is a place for a few panels on another display. Tabs in it are enough.                                                                                                                                                        | Sides and edges in floating windows: each would be a second main window.                                                                                                                                                                                |
| D8  | The layout is a description of the picture                                             | It can be read, compared and written by hand, and it cannot be ambiguous.                                                                                                                                                        | The anchors, for [the reasons above](#why-not-anchors). Or the operations that led here, to be repeated: they grow, and depend on how operations work.                                                                                                  |
| D9  | The simplest alternative, saving only the sizes and what is closed, is not enough      | It keeps a fixed arrangement. As soon as one panel is moved, it is lost at the next start.                                                                                                                                       | Not saving places.                                                                                                                                                                                                                                      |
| D10 | The host does the dragging and reports the final host, the dock and the position, once | One report is the least that docking must know. A drag crosses windows, and only the host knows them.                                                                                                                            | A contract for dragging beside the host: Docking would describe a drag that it does not see. Aura's `ITabStrip` on Docking's own tabs: fifteen members about animation and coordinates in a control that should show panels.                            |
| D11 | The host brings the tabs                                                               | Who drags a tab must own it: its picture, its gap, its way back. And tabs look as they do elsewhere in the application.                                                                                                          | Docking's own tabs, which every host then moves about. They stay for `FixedDockingHost`, where nothing is dragged.                                                                                                                                      |
| D12 | Aura's host is a project of its own, `Aura.Docking`                                    | Neither Docking nor Aura knows the other, and no application writes the code again.                                                                                                                                              | In the project Aura itself, where the one for documents is. That one needs only a project of contracts. This one needs all of Docking, and every application with Aura would get it.                                                                    |
| D13 | A host says where it is in its own words                                               | A display means nothing to a panel. The places in the arrangement are docking's, so a layout can be opened in another kind of host.                                                                                              | Screen coordinates. They are wrong in a panel.                                                                                                                                                                                                          |
| D14 | The buttons of a dock show only while it is in use                                     | Three buttons on each of ten docks are thirty that nobody looks at.                                                                                                                                                              | Always, as before: easier to find, and always in the way. A menu for each dock: one more click for each use.                                                                                                                                            |
| D15 | A dock is one outlined shape, and the line tells which one is in use                   | People see at once where a dock ends, which name belongs to it, and where they type.                                                                                                                                             | A line under the shown tab, and a dock without a border, as before: the tab, the buttons and the content are three things, and the dock in use is found by looking for a short line.                                                                    |
| D16 | `Docker` holds the dock in use, and input and operations change it                     | One place knows it, for all windows, and it can be proven without one.                                                                                                                                                           | Following the keyboard focus in each dock. WinUI moves it when a view changes its place, so the line went out or to another dock after a drop.                                                                                                          |
| D17 | A few shortcuts for the dock in use, and no keyboard focus in the tabs                 | Switching, floating, putting back and closing are done all day.                                                                                                                                                                  | Tabs that take the focus and arrow keys: one more stop for the Tab key in every dock.                                                                                                                                                                   |
| D18 | One key puts all floating panels back                                                  | It always works, whatever the reason that a window cannot be seen.                                                                                                                                                               | Only looking for a display that is on. It is done too, when a window opens again, but not every display says that it is off.                                                                                                                            |
| D19 | A panel comes back as it was closed, docked or floating                                | Whoever put a panel on another display wants it there, and closing it says nothing else.                                                                                                                                         | Always docked in its place. It has to be dragged out again each time.                                                                                                                                                                                   |

## 8. Limits

- **Panels.** An application has about ten to thirty. The tree is small, and it
  may be searched for each operation.
- **Building the picture again** happens after each change except a new size. It
  must not be seen: views are reused, and the grids alone are new. While a
  splitter is dragged, nothing is built, and sizes are taken 50 ms after it
  rests.
- **Small windows.** No dock is drawn smaller than 90 pixels. When a window is
  too small for all of them, what does not fit is cut off, and the layout keeps
  the sizes that were set.
- **Dragging** is as fast as the host makes it. Aura follows the mouse 120 times
  a second. Docking does nothing until the drop.
- **Views that remember their window.** A view that moves to another window must
  ask for it again. This is a rule for panels: what they need of a window, they
  ask for when they use it.
- **One thread.** All hosts of a `Docker` are on its UI thread.

## 9. Proof

Everything up to the picture is proven without a window, with a host that only
notes what it was asked. The [demo application](../samples/DemoApp) shows the
rest, in two hosts: Aura's, and one that it has itself, in a panel, where a
floating dock is a box. Two so different hosts are the proof that the contract
is not Aura's in disguise.

| #   | Given, when, then                                                                                                                                                                                              | Checked by         |
| --- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------ |
| S1  | Given A, B, C in a row, when X is docked left of B, then the row is A, X, B, C. The same for each side and each position.                                                                                      | Unit test          |
| S2  | Given three tabs, when the second is moved, then the other two stay in order, and one of them shows.                                                                                                           | Unit test          |
| S3  | Given a docked panel, when a new host is reported as the end of its drag, then that host shows it with the same view, and neither a grid nor a tray draws it.                                                  | Unit test, by hand |
| S4  | Given the second of three tabs floats, when it is put back, then it is the second of three and shows.                                                                                                          | Unit test          |
| S5  | Given a minimized dock with three tabs, when the third name is clicked, then the dock is docked and the third shows.                                                                                           | Unit test          |
| S6  | Given the second of three is closed, when a panel with its id is shown, then it is the second of three.                                                                                                        | Unit test          |
| S7  | Given two docks on the left edge, when a third is docked to it, then it is next to the document.                                                                                                               | Unit test          |
| S8  | Given any arrangement, made by a few hundred random operations, when it is described and restored, then the description of the new one is equal.                                                               | Unit test          |
| S9  | Given a floating panel, when its former neighbors move to another edge and it is put back, then it is on its edge, alone.                                                                                      | Unit test          |
| S10 | Given a layout with a panel that cannot be made, when it is restored, then every other panel has its place and size.                                                                                           | Unit test          |
| S11 | Given a floating window on a display, when the display is gone and the application starts, then the window is over the main window.                                                                            | By hand            |
| S12 | Given any arrangement, when a move or a drag is started and ended with Esc, then its description has not changed.                                                                                              | Unit test          |
| S13 | Given a host that makes no other, although it can, when a panel floats, then its state and the description are as before.                                                                                      | Unit test          |
| S14 | Given a move, when an arrow key is pressed, then the nearest dock in that direction is aimed at. A panel is moved, floated and put back without a mouse.                                                       | Unit test, by hand |
| S15 | Given three tabs, when the third is dropped before the first, then the order is third, first, second, also after it was described and restored.                                                                | Unit test          |
| S16 | Given two docks in the main host and two floating hosts, when each is reported as the end of a drag, then the panel is a tab at that position, and its place follows the table of [dragging](#dragging-a-tab). | Unit test, by hand |
| S16 | Given an application with documents and panels, when a panel is dragged over the tabs of the documents, then it does not enter them.                                                                           | By hand            |
| S17 | Given two `Docker`s, one in a panel of the other, when the end of a drag names a host of the other one, then it is refused and both descriptions are as before.                                                | Unit test, by hand |
| S18 | Given a layout with a floating panel, when it is restored in a host that makes no others, then the panel is docked in its place.                                                                               | Unit test          |
| S19 | Given a panel that was closed while it floated, when it is shown, then it floats where it was, with the others of its window; and it is docked when no window can be made.                                     | Unit test          |

## 10. Impact

- `DockingState.Floating` now means another host than the main one. Today its
  comment speaks of something shown for a moment.
- A `Docker` is made with its main host. An application no longer takes
  `GridFlowLayout.CurrentGrid` and shows it: the layout engine gives it to the
  host. One that wants no more than today uses `FixedDockingHost`.
- `Aura.Docking` is a new project in the group of Aura. It depends on Docking
  and on Aura. Neither of them changes its dependencies.
- A `TabStrip` of Aura can be taken out of a window and put in again, as each
  new layout does. It tells the place of a drop on the screen, and not in its
  window. Its tabs can be small, and only names, and it says where the selected
  one is. It can list the tabs that have no room, and says how narrow it can be.
  A `ToolWindow` can leave Esc to its view, and give it the title bar, and have
  a border of another color.
- `DockPanel` gets its tabs from the host. `DockableTabsBar` stays, as the tabs
  of `FixedDockingHost`.
- `IDocker.FloatAsync` replaces `FloatDock`. `PinDock` puts a floating dock
  back.
- `LayoutEngine` gets a third thing to place beside docks and trays: the dock of
  a floating host. An engine that an application has written itself must add it.
- The view of a panel belongs to the layout engine and no longer to its
  `DockPanel`, so that it goes with the panel to another dock or window. Today
  it is released and made again.
- `CloseDock` keeps the places of the panels it closes. An application that
  remembers closed panels itself can delete that.
- An application that saves anchors changes to the layout. The anchors stay what
  they are for: saying where to dock.
- The rule that a panel keeps its place changes the snapshots of the unit tests
  that print the tree.

## 11. Reference

### The layout

```text
DockingLayout
  Edges      from the document outwards
    Side     left, right, top, bottom
    Content  a Dock, a Row or a Column
  Floating
    Panels   ids, in the order of the tabs, and which are closed
    Shown    id
    Host     where it is, in the host's own words

Dock         Panels (id, and away: floating or closed), Shown, Width, Height, Minimized
Row, Column  Parts, each a Dock, a Row or a Column
```

The log viewer of section 1, with Output on the second display and Search
closed:

```json
{
  "edges": [
    {
      "side": "bottom",
      "content": {
        "panels": [
          { "id": "output", "away": "floating" },
          { "id": "errors" },
          { "id": "history" }
        ],
        "shown": "errors",
        "height": "170"
      }
    },
    {
      "side": "left",
      "content": {
        "panels": [{ "id": "files" }, { "id": "search", "away": "closed" }],
        "shown": "files",
        "width": "200"
      }
    }
  ],
  "floating": [
    {
      "panels": [{ "id": "output" }],
      "shown": "output",
      "host": "2:1960,80 900x600"
    }
  ]
}
```

### What is added

```csharp
public interface IDockingHost
{
    // A drag of a tab has ended. Raised once, and not after Esc.
    event EventHandler<DragEndedEventArgs>? DragEnded;

        // A person has closed this host alone.
    event EventHandler? Closed;

    // A person has moved this host or changed its size, and it rests.
    event EventHandler? PlacementChanged;

    // The main host that this one belongs to, or null for a main host. It tells
    // Docker which hosts are its own.
    IDockingHost? Main { get; }

    // Whether this host can make others. If not, nothing floats.
    bool CanCreateHost { get; }

    // Where this host is, in its own words. Docking stores it and never reads it.
    string? Placement { get; }

    void Show(UIElement content);

    // The tabs of a dock. They follow its panels and the one that shows, and say
    // with DockPanel.SetShownTabBounds where its tab is.
    UIElement CreateTabs(IDock dock);

    // Another host of the same Docker, or null when none can be made.
    // People go on in it when they floated a panel, and not when a layout comes back.
    Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true);

    // Puts a floating host where another one was.
    Task MoveToAsync(string placement);

    void Close();
}

// Where a panel ended. A host that was made for the drag has no dock yet.
public sealed record DragEnd(IDockable Panel, IDockingHost Host, IDock? Dock = null, int Position = -1);

public sealed class DragEndedEventArgs(DragEnd end) : EventArgs
{
    public DragEnd End { get; } = end;

    // Set by Docker. When false, the host shows again what its docks say.
    public bool Accepted { get; set; }
}

public interface IDocker
{
    // The host with the document and the edges.
    IDockingHost Host { get; }

    // Moves panels of one dock to a new place. The rest of that dock stays.
    void Move(IReadOnlyList<IDockable> panels, Anchor anchor);

    // Puts a panel where a drag has ended. False when that is not possible.
    bool Attach(DragEnd end);

    // Shows panels of one dock in another host, where they floated last if they
    // did. False when there is none. PinDock puts them back.
    Task<bool> FloatAsync(IReadOnlyList<IDockable> panels);

        // Puts the panels of all floating docks back.
    void PinFloatingDocks();

    // Closes one panel, and keeps its place.
    void Close(IDockable panel);

    // Shows a panel in the place it had, or else at the anchor.
    Task ShowAsync(IDockable panel, Anchor? otherwise = null);

    // What was saved is checked with DockingLayout.CanBeRestored first.
    DockingLayout DescribeLayout();
    Task RestoreLayoutAsync(DockingLayout layout, Func<string, IDockable?> create);
}
```

### The keys while moving

| Key        | Does                                   |
| ---------- | -------------------------------------- |
| Arrow keys | Aim at the next dock in that direction |
| H, J, K, L | Left, below, above, right              |
| O          | The middle: become a tab there         |
| F          | Float                                  |
| T          | Take all of its tabs, or only this one |
| Esc        | End, and change nothing                |

### The shortcuts of the dock in use

| Key                     | Does                                          |
| ----------------------- | --------------------------------------------- |
| Ctrl+Page Down, Page Up | Show the next tab, the one before             |
| Alt+Enter               | Float the panel that shows, or put it back    |
| Shift+Esc               | Close the panel that shows                    |
| Alt+Shift+Enter         | Put all floating panels back, in every window |
