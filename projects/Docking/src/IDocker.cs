// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;

namespace DroidNet.Docking;

/// <summary>
/// Represents a docker that manages the docking operations and layout of dockable entities within a workspace.
/// </summary>
/// <remarks>
/// The <see cref="IDocker"/> interface provides methods to manage the lifecycle and layout of docks, including docking, floating,
/// minimizing, and resizing operations. It also includes an event to notify when the layout changes.
/// </remarks>
public interface IDocker : IDisposable
{
    /// <summary>
    /// Occurs when the layout of the docker changes.
    /// </summary>
    public event EventHandler<LayoutChangedEventArgs> LayoutChanged;

    /// <summary>
    /// Occurs when a docking maneuver starts or ends in this docker.
    /// </summary>
    public event EventHandler<DockingModeChangedEventArgs> DockingModeChanged;

    /// <summary>
    /// Occurs when another dock is in use, or none any more.
    /// </summary>
    public event EventHandler DockInUseChanged;

    /// <summary>
    /// Gets the dock that people work in, wherever it is shown, or <see langword="null"/> when they use none. It stays the same
    /// until they use another one, or until it is minimized or gone.
    /// </summary>
    public IDock? DockInUse { get; }

    /// <summary>
    /// Gets the main host, which shows the document and the edges.
    /// </summary>
    public IDockingHost Host { get; }

    /// <summary>
    /// Gets the docking maneuver in progress, or <see langword="null"/> when there is none.
    /// </summary>
    public DockingManeuver? Maneuver { get; }

    /// <summary>
    /// Gets the dockables this docker created and that are not disposed yet.
    /// </summary>
    public IReadOnlyCollection<Dockable> Dockables { get; }

    /// <summary>
    /// Finds the host that shows a dock.
    /// </summary>
    /// <param name="dock">The dock.</param>
    /// <returns>Its floating host, or the main host.</returns>
    public IDockingHost HostOf(IDock dock);

    /// <summary>
    /// Finds a dockable this docker created by its identifier.
    /// </summary>
    /// <param name="id">The identifier of the dockable.</param>
    /// <returns>The dockable, or <see langword="null"/> if this docker has no live dockable with that identifier.</returns>
    public Dockable? FindDockable(string id);

    /// <summary>
    /// Creates a dock with an identifier unique in this docker.
    /// </summary>
    /// <typeparam name="TDock">The type of dock to create.</typeparam>
    /// <param name="args">The arguments of the dock's constructor.</param>
    /// <returns>The new dock, not docked yet.</returns>
    /// <exception cref="ObjectCreationException">The dock cannot be created.</exception>
    public TDock CreateDock<TDock>(params object[] args)
        where TDock : Dock;

    /// <summary>
    /// Creates a dockable whose identifier is unique in this docker. The docker forgets the dockable when it is
    /// disposed, and disposes the dockables still alive when the docker is disposed.
    /// </summary>
    /// <typeparam name="TDockable">The type of dockable to create.</typeparam>
    /// <param name="id">The identifier of the dockable, passed first to its constructor.</param>
    /// <param name="args">The other arguments of the dockable's constructor.</param>
    /// <returns>The new dockable, owned by no dock yet.</returns>
    /// <exception cref="InvalidOperationException">This docker already has a dockable with that identifier.</exception>
    /// <exception cref="ObjectCreationException">The dockable cannot be created.</exception>
    public TDockable CreateDockable<TDockable>(string id, params object[] args)
        where TDockable : Dockable;

    /// <summary>
    /// Tells that people work in a dock, because they pressed or typed something there. Showing, moving, dropping and floating a
    /// panel does it too.
    /// </summary>
    /// <param name="dock">
    /// The dock, or <see langword="null"/> for none. One that is not in this docker any more is ignored, because input can arrive
    /// late.
    /// </param>
    public void Use(IDock? dock);

    /// <summary>
    /// Starts a docking maneuver for the specified dock; every dock panel of this docker offers its docking targets.
    /// </summary>
    /// <param name="dock">The dock being docked.</param>
    public void EnterDockingMode(IDock dock);

    /// <summary>
    /// Ends the docking maneuver in progress, if any.
    /// </summary>
    public void LeaveDockingMode();

    /// <summary>
    /// Closes the panels of the specified dock. Their places stay, as with <see cref="Close"/>.
    /// </summary>
    /// <param name="dock">The dock to close.</param>
    public void CloseDock(IDock dock);

    /// <summary>
    /// Docks the specified dock at the given anchor point.
    /// </summary>
    /// <param name="dock">The dock to dock.</param>
    /// <param name="anchor">The anchor point where the dock will be docked.</param>
    /// <param name="minimized">A value indicating whether the dock should be minimized. The default is <see langword="false"/>.</param>
    public void Dock(IDock dock, Anchor anchor, bool minimized = false);

    /// <summary>
    /// Moves panels of one dock to a new place. The rest of that dock stays, and so do the places of its panels that are away.
    /// </summary>
    /// <param name="panels">The panels, which are in one dock.</param>
    /// <param name="anchor">
    /// The new place: an edge, a side of another panel's place, or <see cref="AnchorPosition.With"/> it. The docker owns the
    /// anchor afterwards.
    /// </param>
    /// <exception cref="ArgumentException">The panels are not in one dock of this docker, or the anchor is no place for them.</exception>
    /// <exception cref="InvalidOperationException">The panels cannot leave their dock, or the other dock takes none.</exception>
    public void Move(IReadOnlyList<IDockable> panels, Anchor anchor);

    /// <summary>
    /// Puts a panel where the drag of its tab has ended. In the main host the panel has its place there from now on. In another
    /// host it floats, and its place stays where it is.
    /// </summary>
    /// <param name="dragEnd">Where the drag has ended.</param>
    /// <returns>
    /// <see langword="false"/> when that is not possible: the panel or the host is not one of this docker, or the dock is not in
    /// that host or takes no panel. Nothing has changed then.
    /// </returns>
    public bool Attach(DragEnd dragEnd);

    /// <summary>
    /// Shows panels of one dock in another host, where they were when they floated last. Their places stay. To put them back, use
    /// <see cref="PinDock"/> with the dock they are in then.
    /// </summary>
    /// <param name="panels">The panels, which are in one dock.</param>
    /// <returns><see langword="false"/> when there is no other host. Nothing has changed then.</returns>
    /// <exception cref="ArgumentException">The panels are not in one dock of this docker.</exception>
    public Task<bool> FloatAsync(IReadOnlyList<IDockable> panels);

    /// <summary>
    /// Puts the panels of all floating docks back into their places, wherever their hosts are. It is the way to reach one that
    /// nobody can see, such as a window on a display that is switched off.
    /// </summary>
    public void PinFloatingDocks();

    /// <summary>
    /// Closes and disposes a panel. Its place stays: a panel that is created with the same identifier later comes back to it with
    /// <see cref="ShowAsync"/>.
    /// </summary>
    /// <param name="panel">The panel.</param>
    /// <exception cref="InvalidOperationException">The panel is in a dock that cannot be closed.</exception>
    public void Close(IDockable panel);

    /// <summary>
    /// Shows a panel: in the dock it is in, or as it was before it was closed, or else at an anchor. A panel that floated when it was
    /// closed floats again, where it was. When it cannot, it is docked in its place.
    /// </summary>
    /// <param name="panel">The panel.</param>
    /// <param name="otherwise">
    /// Where to dock a panel that never had a place. By default it is the left edge. The docker owns the anchor afterwards.
    /// </param>
    /// <returns>
    /// A task that completes when the panel shows. It takes time only when another host has to be made.
    /// </returns>
    /// <exception cref="ArgumentException">The panel was not created by this docker, or is disposed.</exception>
    public Task ShowAsync(IDockable panel, Anchor? otherwise = null);

    /// <summary>
    /// Describes the arrangement.
    /// </summary>
    /// <returns>The description, which can be saved and restored.</returns>
    public DockingLayout DescribeLayout();

    /// <summary>
    /// Brings back an arrangement that was described. The document stays. A panel that exists already is moved, one that the
    /// layout does not name is closed, and one that cannot be made loses its place.
    /// </summary>
    /// <param name="layout">The description.</param>
    /// <param name="create">
    /// Creates the panel with an identifier in this docker, or returns <see langword="null"/> when there is no such panel.
    /// </param>
    /// <returns>A <see cref="Task"/> representing the asynchronous operation.</returns>
    /// <exception cref="ArgumentException">The description contradicts itself. Nothing has changed.</exception>
    public Task RestoreLayoutAsync(DockingLayout layout, Func<string, IDockable?> create);

    /// <summary>
    /// Minimizes the specified dock.
    /// </summary>
    /// <param name="dock">The dock to minimize.</param>
    public void MinimizeDock(IDock dock);

    /// <summary>
    /// Pins the specified dock, making it always visible. When it floats, each of its panels goes back to its own place.
    /// </summary>
    /// <param name="dock">The dock to pin.</param>
    public void PinDock(IDock dock);

    /// <summary>
    /// Resizes the specified dock to the given width and height.
    /// </summary>
    /// <param name="dock">The dock to resize.</param>
    /// <param name="width">The new width of the dock. If <see langword="null"/>, the width remains unchanged.</param>
    /// <param name="height">The new height of the dock. If <see langword="null"/>, the height remains unchanged.</param>
    public void ResizeDock(IDock dock, Width? width, Height? height);

    /// <summary>
    /// Dumps the current state of the workspace for debugging purposes.
    /// </summary>
    public void DumpWorkspace();

    /// <summary>
    /// Applies the specified layout engine to the docker.
    /// </summary>
    /// <param name="layoutEngine">The layout engine to apply.</param>
    public void Layout(LayoutEngine layoutEngine);
}
