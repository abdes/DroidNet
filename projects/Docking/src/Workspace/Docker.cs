// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using DroidNet.Docking.Detail;
using DroidNet.Docking.Utils;
using static DroidNet.Docking.Workspace.TreeTraversal;

namespace DroidNet.Docking.Workspace;

/// <summary>
/// The main interface to the docking workspace. Manages the docks and the workspace layout.
/// </summary>
/// <remarks>
/// <para>
/// The <see cref="Docker"/> class is responsible for managing the docking operations and layout of dockable entities within a workspace.
/// It provides methods to dock, undock, minimize, pin, float, and resize docks, ensuring a flexible and organized workspace.
/// </para>
/// <para>
/// This class also handles the layout changes and triggers events to notify when the layout is updated.
/// </para>
/// <para>
/// Each docker owns the docks and dockables it creates: their identifiers are unique within it, so several dockers, one per
/// window, can use the same dockable identifiers at the same time.
/// </para>
/// </remarks>
/// <example>
/// <para>
/// To create a new instance of <see cref="Docker"/> and initialize the docking workspace, use the following code:
/// </para>
/// <code><![CDATA[
/// var docker = new Docker(host);
/// var centerDock = docker.CreateDock<CenterDock>();
/// var anchor = new Anchor(AnchorPosition.Center);
/// docker.Dock(centerDock, anchor);
/// ]]></code>
/// </example>
public partial class Docker : IDocker
{
    private readonly DockingTreeNode root;
    private readonly CenterGroup center;

    // The edges that are used.
    private readonly Dictionary<AnchorPosition, LayoutSegment> edges = [];

    private int changeDepth;
    private LayoutChangeReason? pendingChange;
    private bool isDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="Docker"/> class.
    /// </summary>
    /// <param name="host">The host that shows the document and the edges.</param>
    public Docker(IDockingHost host)
    {
        ArgumentNullException.ThrowIfNull(host);
        this.Host = host;
        this.Host.DragEnded += this.OnDragEnded;

        this.root = new DockingTreeNode(this, new LayoutGroup(this));
        this.center = new CenterGroup(this);
        var centerNode = new DockingTreeNode(this, this.center);
        try
        {
            this.root.AddChildLeft(centerNode, DockGroupOrientation.Horizontal);
            centerNode = null; // Dispose ownership transferred to root
        }
        finally
        {
            centerNode?.Dispose();
        }
    }

    /// <inheritdoc/>
    public event EventHandler<LayoutChangedEventArgs>? LayoutChanged;

    /// <inheritdoc/>
    public IDockingHost Host { get; }

    /// <inheritdoc/>
    public void DumpWorkspace() => this.root.Dump();

    /// <inheritdoc />
    public void Dispose()
    {
        this.Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    /// <summary>
    /// Releases the unmanaged resources used by the <see cref="Docker"/> and optionally releases the managed resources.
    /// </summary>
    /// <param name="disposing">
    /// <see langword="true"/> to release both managed and unmanaged resources; <see langword="false"/> to release only unmanaged resources.
    /// </param>
    protected virtual void Dispose(bool disposing)
    {
        if (this.isDisposed)
        {
            return;
        }

        if (disposing)
        {
            /* Dispose of managed resources */

            // What goes away now is no arrangement that anybody made.
            this.LayoutChanged = null;
            this.Host.DragEnded -= this.OnDragEnded;
            this.CloseFloatingDocks();

            this.root.Dispose();
            this.center.Dispose(); // For completeness, but should have been disposed of already in the root
            this.DisposeDockables();
        }

        /* Dispose of unmanaged resources */

        this.isDisposed = true;
    }
}

/// <content>
/// Dock management.
/// </content>
public partial class Docker
{
    /// <inheritdoc/>
    public void Dock(IDock dock, Anchor anchor, bool minimized = false)
    {
        if (minimized && !dock.CanMinimize)
        {
            throw new InvalidOperationException($"dock `{dock}` cannot be minimized");
        }

        if (dock.State == DockingState.Floating)
        {
            this.DockFloating(dock, anchor, minimized);
            return;
        }

        // Everything that can be wrong is found before anything changes.
        var anchorDock = this.FindAnchorDock(dock, anchor);

        using var change = this.BeginChange();

        if (dock.State != DockingState.Undocked)
        {
            this.Undock(dock);
        }

        // The panels get their place here, whatever place they had before they were closed.
        foreach (var id in dock.AsDock().Places)
        {
            this.ForgetPlace(id);
        }

        if (anchorDock is null)
        {
            this.DockToRoot(dock, anchor.Position);
        }
        else if (anchor.Position == AnchorPosition.With)
        {
            this.DockWith(dock, anchorDock);
            anchor.Dispose();
            return;
        }
        else
        {
            this.DockBeside(dock, anchorDock, anchor);
        }

        dock.AsDock().Anchor = anchor;
        dock.AsDock().Docker = this;

        if (minimized)
        {
            this.MinimizeDock(dock);
        }
        else
        {
            this.PinDock(dock);
        }

        this.ConsolidateUp(dock.AsDock().Group);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    /// <inheritdoc/>
    public void MinimizeDock(IDock dock)
    {
        if (dock.State == DockingState.Minimized)
        {
            return;
        }

        if (!dock.CanMinimize)
        {
            throw new InvalidOperationException($"dock `{dock}` cannot be minimized");
        }

        if (dock.State == DockingState.Floating)
        {
            throw new InvalidOperationException($"dock `{dock}` floats, and only a dock in its place can be minimized");
        }

        // Add the dock to the minimized docks list of the closest tray group.
        var tray = this.FindTrayForDock(dock.AsDock());
        tray.AddDock(dock);
        dock.AsDock().State = DockingState.Minimized;
        this.EndUseOf(dock);

        this.FireLayoutChangedEvent(LayoutChangeReason.Docking);
    }

    /// <inheritdoc/>
    public void PinDock(IDock dock)
    {
        if (dock.State == DockingState.Pinned)
        {
            return;
        }

        if (dock.State is DockingState.Floating)
        {
            this.PutBack(dock.AsDock());
            return;
        }

        if (dock.State is DockingState.Minimized)
        {
            // Remove the dock from the minimized docks list of the closest tray group.
            var tray = this.FindTrayForDock(dock.AsDock());
            var removed = tray.RemoveDock(dock);
            Debug.Assert(removed, $"was expecting the dock `{dock}` to be in the tray");
        }

        dock.AsDock().State = DockingState.Pinned;

        this.FireLayoutChangedEvent(LayoutChangeReason.Docking);
    }

    /// <inheritdoc/>
    public void ResizeDock(IDock dock, Width? width, Height? height)
    {
        if (dock.State == DockingState.Floating)
        {
            // Its host decides how large it is, and the panels keep the size of their places.
            return;
        }

        var sizeChanged = false;

        if (width != null && !dock.Width.Equals(width))
        {
            dock.AsDock().Width = width;
            sizeChanged = true;
        }

        if (height != null && !dock.Height.Equals(height))
        {
            dock.AsDock().Height = height;
            sizeChanged = true;
        }

        if (sizeChanged && dock.State == DockingState.Pinned)
        {
            this.FireLayoutChangedEvent(LayoutChangeReason.Resize);
        }
    }

    /// <inheritdoc/>
    public void CloseDock(IDock dock)
    {
        if (!dock.CanClose)
        {
            throw new InvalidOperationException($"dock `{dock}` cannot be closed");
        }

        using var change = this.BeginChange();

        foreach (var panel in dock.Dockables.ToList())
        {
            this.Close(panel);
        }

        // Closing the last panel removes a dock without places. One that never had a panel is still there.
        if (dock.AsDock().Places.Count == 0)
        {
            this.RemoveDock(dock.AsDock());
        }

        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    private void DockFloating(IDock dock, Anchor anchor, bool minimized)
    {
        using var change = this.BeginChange();

        var panels = dock.Dockables.ToList();
        this.Move(panels, anchor);
        if (minimized)
        {
            this.MinimizeDock(panels[0].Owner!);
        }
    }

    private void DockBeside(IDock dock, Dock anchorDock, Anchor anchor)
    {
        var group = (LayoutDockGroup)anchorDock.Group!;

        // Determine the required orientation based on the requested relative positioning.
        var requiredOrientation = anchor.Position is AnchorPosition.Left or AnchorPosition.Right
            ? DockGroupOrientation.Horizontal
            : DockGroupOrientation.Vertical;

        // If the required orientation is different from our orientation, we need to repartition by splitting it around
        // the relativeTo dock. Otherwise, we just add the new dock to the group's dock list.
        if (group.Orientation != DockGroupOrientation.Undetermined && group.Orientation != requiredOrientation)
        {
            var groupNode = this.FindNode(group) ?? throw new ArgumentException(
                $"anchor dock is in a group ({group}) that cannot be found in the docking tree",
                nameof(anchor));
            group = groupNode.Repartition(anchorDock, requiredOrientation);
        }

        group.AddDock(dock, anchor);
    }

    private void DockWith(IDock dock, Dock anchorDock)
    {
        dock.MigrateDockables(anchorDock);
        dock.Dispose();
        this.FireLayoutChangedEvent(LayoutChangeReason.Docking);
    }

    // Adds a dock at the end of an edge.
    private void AddToEdge(DockingTreeNode edge, IDock dock)
    {
        var orientation = edge.Value.Orientation;
        var newNode = this.NewDockNode(dock);
        try
        {
            // The new dock stands next to the document, along all that is on the edge already.
            if (edge.Left?.Value is TrayGroup)
            {
                if (edge.Right is { } content)
                {
                    edge.AddChildAfter(newNode, content, orientation);
                }
                else
                {
                    edge.AddChildRight(newNode, orientation);
                }
            }
            else if (edge.Left is { } content)
            {
                edge.AddChildBefore(newNode, content, orientation);
            }
            else
            {
                edge.AddChildLeft(newNode, orientation);
            }

            newNode = null; // Dispose ownership transferred to edge
        }
        finally
        {
            newNode?.Dispose();
        }
    }

    private void Undock(IDock dock)
    {
        if (dock.State == DockingState.Undocked)
        {
            return;
        }

        if (dock.State is DockingState.Minimized)
        {
            // Remove the dock from the minimized docks list of the closest tray group.
            var tray = this.FindTrayForDock(dock.AsDock());
            var removed = tray.RemoveDock(dock);
            Debug.Assert(removed, $"was expecting the dock `{dock}` to be in the tray");
        }

        // Remove the dock from its containing group
        var dockImpl = dock.AsDock();
        Debug.Assert(dockImpl.Group is not null, $"expecting an already docked dock `{dock}` to have a non-null group");
        var group = dockImpl.Group;
        _ = group.RemoveDock(dock);

        dockImpl.State = DockingState.Undocked;
        dockImpl.Docker = null;

        this.ConsolidateUp(group);

        // We do not trigger a LayoutChanged event because the undocking will always be followed by another operation,
        // which, if needed, will trigger the event.
    }

    private TrayGroup FindTrayForDock(Dock dock)
    {
        Debug.Assert(dock.Group is not null, "cannot minimize a dock that does not belong to a group.");

        var node = this.FindNode(dock.Group)!;

        // Walk the docking tree up until we find the edge, which has the tray.
        while (node is not null)
        {
            if (node.Left?.Value is TrayGroup leftAsTray)
            {
                return leftAsTray;
            }

            if (node.Right?.Value is TrayGroup rightAsTray)
            {
                return rightAsTray;
            }

            node = node.Parent;
        }

        throw new InvalidOperationException($"dock `{dock}` cannot be minimized. Could not find a tray in its branch.");
    }

    private void DockToRoot(IDock dock, AnchorPosition position)
    {
        if (position == AnchorPosition.Center)
        {
            // Sanity checks on the dock type used for the center dock
            Debug.Assert(!dock.CanMinimize, "the center dock cannot be minimized");
            Debug.Assert(!dock.CanClose, "the center dock cannot be closed");

            this.center.AddDock(dock);
            return;
        }

        // We must always find an edge node if there is an edge segment.
        var edgeNode = this.edges.TryGetValue(position, out var edge) ? this.FindNode(edge)! : this.InitEdgeNode(position);
        this.AddToEdge(edgeNode, dock);
    }

    private DockingTreeNode InitEdgeNode(AnchorPosition position)
    {
        if (position is AnchorPosition.Center or AnchorPosition.With)
        {
            throw new ArgumentException(
                "edge nodes can only be positioned left, top, right or bottom",
                nameof(position));
        }

        var orientation = position is AnchorPosition.Left or AnchorPosition.Right
            ? DockGroupOrientation.Horizontal
            : DockGroupOrientation.Vertical;

        var disposeTrayNode = new DockingTreeNode(this, new TrayGroup(this, position));
        var disposeEdgeNode = new DockingTreeNode(this, new EdgeGroup(this, orientation));

        try
        {
            if (position is AnchorPosition.Left or AnchorPosition.Top)
            {
                disposeEdgeNode.AddChildLeft(disposeTrayNode, orientation);
                this.AddBeforeCenter(disposeEdgeNode, orientation);
            }
            else
            {
                disposeEdgeNode.AddChildRight(disposeTrayNode, orientation);
                this.AddAfterCenter(disposeEdgeNode, orientation);
            }

            this.edges[position] = disposeEdgeNode.Value;

            var newNode = disposeEdgeNode;

            disposeTrayNode = null; // Dispose ownership transferred
            disposeEdgeNode = null; // Dispose ownership transferred

            return newNode;
        }
        finally
        {
            disposeEdgeNode?.Dispose();
            disposeTrayNode?.Dispose();
        }
    }

    private DockingTreeNode FindCenterNode()
    {
        var centerNode = this.FindNode(this.center);
        Debug.Assert(centerNode is not null, "center node should be initialized before it is accessed");
        return centerNode;
    }

    // Makes a node with a group that has only this dock.
    private DockingTreeNode NewDockNode(IDock dock)
    {
        var group = new LayoutDockGroup(this);
        try
        {
            group.AddDock(dock);
            var node = new DockingTreeNode(this, group);
            group = null; // Dispose ownership transferred to the node
            return node;
        }
        finally
        {
            group?.Dispose();
        }
    }

    private DockingTreeNode? FindNode(LayoutSegment segment)
    {
        DockingTreeNode? result = null;

        DepthFirstInOrder(this.root, Visitor);
        return result;

        bool Visitor(BinaryTreeNode<LayoutSegment>? node)
        {
            if (node is null || node.Value != segment)
            {
                // Continue traversal
                return true;
            }

            result = (DockingTreeNode?)node;

            // Stop traversal
            return false;
        }
    }

    private void AddBeforeCenter(DockingTreeNode node, DockGroupOrientation orientation)
    {
        var centerNode = this.FindCenterNode();
        Debug.Assert(centerNode.Parent is not null, "center always has a parent");
        centerNode.Parent.AddChildBefore(node, centerNode, orientation);
    }

    private void AddAfterCenter(DockingTreeNode node, DockGroupOrientation orientation)
    {
        var centerNode = this.FindCenterNode();
        Debug.Assert(centerNode.Parent is not null, "center always has a parent");
        centerNode.Parent.AddChildAfter(node, centerNode, orientation);
    }
}

/// <content>
/// Workspace layout management.
/// </content>
public partial class Docker
{
    /// <inheritdoc/>
    public void Layout(LayoutEngine layoutEngine)
    {
        MeasureSegments(this.root);

        layoutEngine.Reset();
        var flow = layoutEngine.StartLayout(this.root.Value);
        layoutEngine.PushFlow(flow);
        Layout(this.root, layoutEngine);
        Debug.Assert(flow == layoutEngine.CurrentFlow, "some pushes were not matched by pops");

        foreach (var (host, dock) in this.floatingDocks)
        {
            layoutEngine.PlaceFloatingDock(dock, host);
        }

        layoutEngine.EndLayout();
    }

    private static bool HasNames(TrayGroup tray) => tray.Docks.Any(dock => !dock.AsDock().IsAway);

    private static bool IsShown(DockingTreeNode? node)
        => node is not null && node.Value switch
        {
            TrayGroup tray => HasNames(tray),
            DockGroup group => group.Docks.Any(IsDrawn),
            _ => IsShown(node.Left) || IsShown(node.Right),
        };

    // A group that shows only one of its docks has no orientation, and needs no grid.
    private static bool NeedsFlow(LayoutSegment segment, LayoutFlow current)
        => segment.Orientation != DockGroupOrientation.Undetermined
            && (segment is not DockGroup group || group.Docks.Where(IsDrawn).Take(2).Count() != 1)
            && current.Direction != segment.Orientation.ToFlowDirection();

    private static void Layout(DockingTreeNode? node, LayoutEngine layoutEngine)
    {
        if (!IsShown(node))
        {
            return;
        }

        var segment = node!.Value;
        if (segment is TrayGroup tray)
        {
            layoutEngine.PlaceTray(tray);
            return;
        }

        var needsFlow = NeedsFlow(segment, layoutEngine.CurrentFlow);
        if (needsFlow)
        {
            layoutEngine.PushFlow(layoutEngine.StartFlow(segment));
        }

        if (segment is DockGroup group)
        {
            foreach (var dock in group.Docks.Where(IsDrawn))
            {
                layoutEngine.PlaceDock(dock);
            }
        }
        else
        {
            Layout(node.Left, layoutEngine);
            Layout(node.Right, layoutEngine);
        }

        if (needsFlow)
        {
            layoutEngine.EndFlow();
            layoutEngine.PopFlow();
        }
    }

    // Changes are told when the outermost operation has ended, once, so that nobody sees or saves a half one.
    private void FireLayoutChangedEvent(LayoutChangeReason reason)
    {
        if (this.changeDepth == 0)
        {
            this.LayoutChanged?.Invoke(this, new LayoutChangedEventArgs(reason));
        }
        else if (this.pendingChange is not LayoutChangeReason.Docking)
        {
            this.pendingChange = reason;
        }
    }

    private ChangeScope BeginChange()
    {
        this.changeDepth++;
        return new ChangeScope(this);
    }

    private void EndChange()
    {
        this.changeDepth--;
        if (this.changeDepth == 0 && this.pendingChange is { } reason)
        {
            this.pendingChange = null;
            this.FireLayoutChangedEvent(reason);
        }
    }

    private void InitiateLayoutRefresh(LayoutChangeReason reason)
    {
        if (reason is LayoutChangeReason.Docking)
        {
            this.UpdateStretchToFill();
        }

        this.FireLayoutChangedEvent(reason);
    }

    private void UpdateStretchToFill()
    {
        var node = this.FindCenterNode().Parent;
        while (node is not null)
        {
            node.Value.StretchToFill = true;
            node = node.Parent;
        }
    }

    private readonly ref struct ChangeScope(Docker docker)
    {
        public void Dispose() => docker.EndChange();
    }
}
