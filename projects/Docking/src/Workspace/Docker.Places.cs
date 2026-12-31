// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;
using static DroidNet.Docking.Workspace.TreeTraversal;

namespace DroidNet.Docking.Workspace;

/// <content>
/// The places of the panels, and what gives them another one or takes them away from it for a while.
/// </content>
public partial class Docker
{
    private const double DefaultWidth = 300;
    private const double DefaultHeight = 200;

    // The floating docks with their hosts, in the order in which they were made.
    private readonly List<(IDockingHost Host, Dock Dock)> floatingDocks = [];

    // The hosts that are gone because all their panels were closed. The first panel that is shown again brings its host back.
    private readonly List<ClosedHost> closedHosts = [];

    // The panels that wait for such a host.
    private readonly Dictionary<Dockable, Task> returning = [];

    // Where panels floated before they were put back.
    private readonly Dictionary<string, string> lastPlacements = new(StringComparer.Ordinal);

    /// <inheritdoc/>
    public IDockingHost HostOf(IDock dock)
        => this.floatingDocks.Find(floating => floating.Dock == dock).Host ?? this.Host;

    /// <inheritdoc/>
    public void Move(IReadOnlyList<IDockable> panels, Anchor anchor)
    {
        ArgumentNullException.ThrowIfNull(anchor);

        var moved = this.CheckPanels(panels);
        var source = moved[0].Owner!.AsDock();
        var target = this.FindMoveTarget(moved, anchor);

        using var change = this.BeginChange();

        if (anchor.Position == AnchorPosition.With)
        {
            var shown = moved.Find(panel => panel.IsActive) ?? moved[0];
            foreach (var panel in moved)
            {
                this.Relocate(panel, target!, position: -1);
            }

            shown.IsActive = true;
            anchor.Dispose();
            if (target!.State == DockingState.Minimized)
            {
                this.PinDock(target);
            }
        }
        else
        {
            this.MoveToAnchor(moved, source, anchor);
        }

        this.Use(moved[0].Owner);

        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    /// <inheritdoc/>
    public bool Attach(DragEnd dragEnd)
    {
        ArgumentNullException.ThrowIfNull(dragEnd);

        if (dragEnd.Panel is not Dockable panel || !this.IsMine(panel) || !IsInDock(panel) || !panel.Owner!.CanClose)
        {
            return false;
        }

        if (!this.TryFindDropTarget(dragEnd, out var target) || (target is not null && target != panel.Owner && !target.AcceptsAnother))
        {
            return false;
        }

        // Whoever drags a tab has given up choosing a place.
        this.LeaveDockingMode();

        using var change = this.BeginChange();

        if (target is null)
        {
            this.FloatIn(dragEnd.Host, [panel], panel);
        }
        else
        {
            this.Relocate(panel, target, dragEnd.Position);
            panel.IsActive = true;
        }

        this.Use(panel.Owner);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
        return true;
    }

    /// <inheritdoc/>
    public async Task<bool> FloatAsync(IReadOnlyList<IDockable> panels)
    {
        var floated = this.CheckPanels(panels);
        var source = floated[0].Owner!;
        if (source.State == DockingState.Floating && source.Dockables.Count == floated.Count)
        {
            return true;
        }

        if (!this.Host.CanCreateHost)
        {
            return false;
        }

        var host = await this.Host.CreateHostAsync(this.lastPlacements.GetValueOrDefault(floated[0].Id)).ConfigureAwait(true);
        if (host is null)
        {
            return false;
        }

        // Making a host takes time, and panels may have been closed meanwhile.
        _ = floated.RemoveAll(panel => !this.IsMine(panel) || !IsInDock(panel));
        if (this.isDisposed || floated.Count == 0)
        {
            host.Close();
            return false;
        }

        this.Float(host, floated);
        return true;
    }

    /// <inheritdoc/>
    public void PinFloatingDocks()
    {
        using var change = this.BeginChange();

        foreach (var (_, dock) in this.floatingDocks.ToList())
        {
            this.PutBack(dock);
        }
    }

    /// <inheritdoc/>
    public void Close(IDockable panel)
    {
        var dockable = panel.AsDockable();
        if (!IsInDock(dockable))
        {
            dockable.Dispose();
            return;
        }

        var dock = dockable.Owner!.AsDock();
        if (!dock.CanClose)
        {
            throw new InvalidOperationException($"dock `{dock}` cannot be closed, and neither can its panels");
        }

        using var change = this.BeginChange();

        // A dock that was never docked is no place to come back to.
        dock.Remove(dockable, keepPlace: dock.State is not DockingState.Undocked);
        dockable.Dispose();
        if (dock.Dockables.Count == 0)
        {
            // Its places are left, and nothing of it is seen.
            this.EndUseOf(dock);
        }

        this.RemoveIfEmpty(dock);

        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    /// <inheritdoc/>
    public Task ShowAsync(IDockable panel, Anchor? otherwise = null)
    {
        var dockable = panel.AsDockable();
        if (!this.IsMine(dockable))
        {
            throw new ArgumentException($"the dockable `{panel.Id}` was not created by this docker, or is disposed", nameof(panel));
        }

        if (IsInDock(dockable))
        {
            otherwise?.Dispose();
            this.BringForward(dockable);
            return Task.CompletedTask;
        }

        if (this.returning.TryGetValue(dockable, out var underway))
        {
            otherwise?.Dispose();
            return underway;
        }

        if (!this.Host.CanCreateHost || this.closedHosts.Find(host => host.Panels.Contains(dockable.Id, StringComparer.Ordinal)) is not { } closed)
        {
            this.Place(dockable, otherwise);
            return Task.CompletedTask;
        }

        var returned = this.ReturnToHostAsync(dockable, closed, otherwise);
        if (!returned.IsCompleted)
        {
            this.returning.Add(dockable, returned);
        }

        return returned;
    }

    /// <summary>
    /// Forgets the place that a panel has in the arrangement, and where it floated, and removes the dock that had nothing else.
    /// </summary>
    /// <param name="id">The identifier of the panel.</param>
    internal void ForgetPlace(string id)
    {
        this.ForgetHost(id);
        if (this.FindPlaceDock(id) is not { } dock)
        {
            return;
        }

        dock.ForgetPlace(id);
        this.RemoveIfEmpty(dock);
    }

    /// <summary>
    /// Tells that another panel of a dock shows.
    /// </summary>
    internal void OnShownChanged() => this.FireLayoutChangedEvent(LayoutChangeReason.Shown);

    private static bool IsInDock(Dockable panel) => panel.Owner?.Dockables.Contains(panel) == true;

    private bool IsMine(Dockable panel) => ReferenceEquals(this.FindDockable(panel.Id), panel);

    private bool IsMyHost(IDockingHost host) => ReferenceEquals(host, this.Host) || ReferenceEquals(host.Main, this.Host);

    private void BringForward(Dockable panel)
    {
        using var change = this.BeginChange();

        if (panel.Owner!.State == DockingState.Minimized)
        {
            this.PinDock(panel.Owner);
        }

        panel.IsActive = true;
        this.Use(panel.Owner);
    }

    // Brings back the host that a panel was closed in, where it was, with the places of all its panels.
    private async Task ReturnToHostAsync(Dockable panel, ClosedHost closed, Anchor? otherwise)
    {
        try
        {
            var host = await this.Host.CreateHostAsync(closed.Placement).ConfigureAwait(true);

            // Making a host takes time, and the panel may have been closed meanwhile.
            if (this.isDisposed || !this.IsMine(panel) || IsInDock(panel))
            {
                host?.Close();
                otherwise?.Dispose();
                return;
            }

            using var change = this.BeginChange();

            // Another panel of the same host may have brought it back meanwhile.
            if (host is not null && this.closedHosts.Remove(closed))
            {
                this.AddFloatingDock(host).SetPlaces(closed.Panels);
            }
            else
            {
                host?.Close();
            }

            this.Place(panel, otherwise);
        }
        finally
        {
            _ = this.returning.Remove(panel);
        }
    }

    // Puts a panel that is in no dock into the host where it floated, or else into its place, or else at an anchor.
    private void Place(Dockable panel, Anchor? otherwise)
    {
        using var change = this.BeginChange();

        if (this.floatingDocks.Find(floating => floating.Dock.Places.Contains(panel.Id, StringComparer.Ordinal)).Dock is { } floatingDock)
        {
            otherwise?.Dispose();
            floatingDock.Return(panel);
        }
        else if (this.FindPlaceDock(panel.Id) is { AcceptsAnother: true })
        {
            otherwise?.Dispose();
            this.ForgetHost(panel.Id);
            this.ReturnToPlace(panel);
        }
        else
        {
            var dock = this.CreateDock<ToolDock>();
            dock.Insert(panel, 0);
            this.DockNew(dock, otherwise);
        }

        this.Use(panel.Owner);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    // Forgets where a panel floated when it was closed.
    private void ForgetHost(string id)
    {
        foreach (var (_, dock) in this.floatingDocks.Where(floating => !floating.Dock.Dockables.Any(panel => string.Equals(panel.Id, id, StringComparison.Ordinal))))
        {
            dock.ForgetPlace(id);
        }

        foreach (var host in this.closedHosts)
        {
            _ = host.Panels.Remove(id);
        }

        _ = this.closedHosts.RemoveAll(host => host.Panels.Count == 0);
    }

    // The docks that places are in: all but the floating ones.
    private List<Dock> PlaceDocks()
        => [.. Flatten(this.root).OfType<DockGroup>().Where(group => group is not TrayGroup).SelectMany(group => group.Docks).Select(dock => dock.AsDock())];

    private Dock? FindPlaceDock(string id) => this.PlaceDocks().Find(dock => dock.Places.Contains(id, StringComparer.Ordinal));

    private Dock? FindAnchorDock(IDock dock, Anchor anchor)
    {
        if (anchor.RelativeTo is null)
        {
            return anchor.Position switch
            {
                AnchorPosition.With => throw new InvalidOperationException("docking to the root cannot be `With`"),
                AnchorPosition.Center when this.center.Docks.Any(other => other != dock) => throw new InvalidOperationException(
                    "the root center group is already populated, dock relative to its content"),
                _ => null,
            };
        }

        var anchorDock = this.FindPlaceDock(anchor.RelativeTo.Id) ?? throw new InvalidOperationException(
            $"invalid anchor for relative docking, its dockable has no place in this docker: {anchor}");
        if (anchorDock == dock)
        {
            throw new ArgumentException($"dock `{dock}` cannot be docked relative to itself", nameof(anchor));
        }

        if (anchor.Position == AnchorPosition.With)
        {
            return dock.CanClose && anchorDock.AcceptsAnother
                ? anchorDock
                : throw new InvalidOperationException(
                    $"dock `{dock}` cannot be closed, or `{anchorDock}` takes no other panel, and it cannot be anchored `with`");
        }

        return anchorDock.Group is LayoutDockGroup
            ? anchorDock
            : throw new InvalidOperationException(
                $"dock `{anchorDock}` does not belong to a {nameof(LayoutDockGroup)} and cannot be used as an anchor");
    }

    private List<Dockable> CheckPanels(IReadOnlyList<IDockable> panels)
    {
        ArgumentNullException.ThrowIfNull(panels);

        var checkedPanels = panels.Distinct().Select(panel => panel.AsDockable()).ToList();
        if (checkedPanels.Count == 0 || !checkedPanels.TrueForAll(panel => this.IsMine(panel) && IsInDock(panel)))
        {
            throw new ArgumentException("expecting panels that this docker created and that are in a dock", nameof(panels));
        }

        var dock = checkedPanels[0].Owner!;
        if (!checkedPanels.TrueForAll(panel => panel.Owner == dock))
        {
            throw new ArgumentException("expecting panels of one dock", nameof(panels));
        }

        return dock.CanClose
            ? checkedPanels
            : throw new InvalidOperationException($"the panels of dock `{dock}` cannot leave it");
    }

    private Dock? FindMoveTarget(List<Dockable> moved, Anchor anchor)
    {
        if (anchor.Position == AnchorPosition.Center || (anchor.Position == AnchorPosition.With && anchor.RelativeTo is null))
        {
            throw new ArgumentException($"panels cannot be moved to {anchor}", nameof(anchor));
        }

        if (anchor.RelativeTo is not { } relativeTo)
        {
            return null;
        }

        if (moved.Exists(panel => ReferenceEquals(panel, relativeTo)))
        {
            throw new ArgumentException("panels cannot be moved relative to one of them", nameof(anchor));
        }

        var target = this.FindPlaceDock(relativeTo.Id)
            ?? throw new ArgumentException($"the dockable of the anchor has no place in this docker: {anchor}", nameof(anchor));
        if (!target.CanClose || (anchor.Position == AnchorPosition.With && target != moved[0].Owner && !target.AcceptsAnother))
        {
            throw new InvalidOperationException($"dock `{target}` takes no panels");
        }

        return target;
    }

    private void MoveToAnchor(List<Dockable> moved, Dock source, Anchor anchor)
    {
        // A dock on the bottom edge is as wide as the window. That is nothing to keep on the left edge.
        var (hasWidth, hasHeight) = this.HasOwnSize(source);

        var dock = source;
        if (source.State == DockingState.Floating || source.Places.Count != moved.Count)
        {
            var shown = moved.Find(panel => panel.IsActive) ?? moved[0];
            dock = this.CreateDock<ToolDock>();
            dock.SetSize(source.Width, source.Height);
            foreach (var panel in moved)
            {
                source.Remove(panel, keepPlace: false);
                this.ForgetPlace(panel.Id);
                dock.Insert(panel, dock.Dockables.Count);
            }

            shown.IsActive = true;
            this.RemoveIfEmpty(source);
        }

        if (anchor.RelativeTo is null)
        {
            dock.SetSize(
                hasWidth && !dock.Width.IsNullOrEmpty ? dock.Width : new Width(DefaultWidth),
                hasHeight && !dock.Height.IsNullOrEmpty ? dock.Height : new Height(DefaultHeight));
        }

        this.Dock(dock, anchor);
    }

    // Whether the width and the height of a dock were chosen, by an edge or by a splitter, or are only what was left.
    private (bool Width, bool Height) HasOwnSize(Dock dock)
    {
        if (dock.Group is null || this.FindNode(dock.Group) is not { } node)
        {
            return (false, false);
        }

        var width = false;
        var height = false;
        if (dock.Group.Docks.Count > 1)
        {
            Count(dock.Group.Orientation);
        }

        for (var parent = node.Parent; parent is not null; parent = parent.Parent)
        {
            if (parent is { Left: not null, Right: not null })
            {
                Count(parent.Value.Orientation);
            }

            if (parent.Value is EdgeGroup)
            {
                break;
            }
        }

        return (width, height);

        void Count(DockGroupOrientation orientation)
        {
            width |= orientation == DockGroupOrientation.Horizontal;
            height |= orientation == DockGroupOrientation.Vertical;
        }
    }

    private bool TryFindDropTarget(DragEnd end, out Dock? target)
    {
        target = null;
        if (!this.IsMyHost(end.Host))
        {
            return false;
        }

        if (ReferenceEquals(end.Host, this.Host))
        {
            target = this.PlaceDocks().Find(dock => dock == end.Dock);
            return target is { CanClose: true, State: DockingState.Pinned };
        }

        target = this.floatingDocks.Find(floating => ReferenceEquals(floating.Host, end.Host)).Dock;
        return end.Dock is null || end.Dock == target;
    }

    // Puts a panel among the tabs of a dock. When that dock floats, the place of the panel stays where it is.
    private void Relocate(Dockable panel, Dock target, int position)
    {
        var owner = panel.Owner!.AsDock();
        var last = owner == target ? target.Dockables.Count - 1 : target.Dockables.Count;
        var index = position < 0 || position > last ? last : position;
        if (owner == target)
        {
            target.Reorder(panel, index);
            return;
        }

        owner.Remove(panel, keepPlace: target.State == DockingState.Floating && owner.State != DockingState.Floating);
        target.Insert(panel, index);
        this.RemoveIfEmpty(owner);
    }

    // Docks at an anchor, or on the left edge when there is none.
    private void DockNew(IDock dock, Anchor? anchor = null)
    {
        anchor ??= new AnchorLeft();
        try
        {
            this.Dock(dock, anchor);
            anchor = null; // The dock owns it now
        }
        finally
        {
            anchor?.Dispose();
        }
    }

    private void ReturnToPlace(Dockable panel)
    {
        var dock = this.FindPlaceDock(panel.Id);
        if (dock is null)
        {
            // Nobody took the place of a panel that floats, unless the application removed its dock.
            dock = this.CreateDock<ToolDock>();
            dock.Insert(panel, 0);
            this.DockNew(dock);
            return;
        }

        dock.Return(panel);
        if (dock.State == DockingState.Minimized)
        {
            this.PinDock(dock);
        }
    }

    private void Float(IDockingHost host, List<Dockable> panels)
    {
        using var change = this.BeginChange();
        this.FloatIn(host, panels, panels.Find(panel => panel.IsActive) ?? panels[0]);
        this.Use(panels[0].Owner);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    private void FloatIn(IDockingHost host, List<Dockable> panels, Dockable shown)
    {
        var dock = this.AddFloatingDock(host);
        foreach (var panel in panels)
        {
            if (IsInDock(panel))
            {
                var owner = panel.Owner!.AsDock();
                owner.Remove(panel, keepPlace: owner.State != DockingState.Floating);
                this.RemoveIfEmpty(owner);
            }

            dock.Insert(panel, dock.Dockables.Count);
        }

        shown.IsActive = true;
    }

    private ToolDock AddFloatingDock(IDockingHost host)
    {
        var dock = this.CreateDock<ToolDock>();
        dock.Docker = this;
        dock.State = DockingState.Floating;

        this.floatingDocks.Add((host, dock));
        host.DragEnded += this.OnDragEnded;
        host.Closed += this.OnHostClosed;
        host.PlacementChanged += this.OnHostPlacementChanged;
        return dock;
    }

    private void PutBack(Dock dock)
    {
        using var change = this.BeginChange();

        var placement = this.HostOf(dock).Placement;
        var shown = dock.ActiveDockable;

        // The one that shows comes last, so that it shows in its place too.
        foreach (var panel in dock.Dockables.OrderBy(panel => panel.IsActive).Select(panel => panel.AsDockable()).ToList())
        {
            if (placement is not null)
            {
                this.lastPlacements[panel.Id] = placement;
            }

            dock.Remove(panel, keepPlace: false);
            this.ReturnToPlace(panel);
        }

        this.Use(shown?.Owner);
        this.RemoveIfEmpty(dock);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    // A dock goes when no panel has a place in it any more, and a floating one with its last panel.
    private void RemoveIfEmpty(Dock dock)
    {
        if (dock.State == DockingState.Floating)
        {
            if (dock.Dockables.Count == 0)
            {
                var host = this.HostOf(dock);
                this.RememberHost(host, dock);
                this.RemoveFloatingDock(dock);
                host.Close();
            }
        }
        else if (dock.State != DockingState.Undocked && dock.CanClose && dock.Places.Count == 0)
        {
            this.RemoveDock(dock);
        }
    }

    // The panels that were closed in a host come back to it, also when it is gone.
    private void RememberHost(IDockingHost host, Dock dock)
    {
        if (dock.Places.Count != 0)
        {
            this.closedHosts.Add(new ClosedHost([.. dock.Places], host.Placement));
        }
    }

    private void RemoveDock(Dock dock)
    {
        this.EndManeuverOf(dock);
        this.EndUseOf(dock);
        this.Undock(dock);
        dock.Dispose();
    }

    private void RemoveFloatingDock(Dock dock)
    {
        this.EndManeuverOf(dock);
        this.EndUseOf(dock);

        var host = this.HostOf(dock);
        host.DragEnded -= this.OnDragEnded;
        host.Closed -= this.OnHostClosed;
        host.PlacementChanged -= this.OnHostPlacementChanged;
        _ = this.floatingDocks.RemoveAll(floating => floating.Dock == dock);

        dock.State = DockingState.Undocked;
        dock.Dispose();
    }

    private void CloseFloatingDocks(HashSet<Dock>? except = null)
    {
        foreach (var (host, dock) in this.floatingDocks.Where(entry => except?.Contains(entry.Dock) != true).ToList())
        {
            this.RemoveFloatingDock(dock);
            host.Close();
        }
    }

    private void OnDragEnded(object? sender, DragEndedEventArgs args)
    {
        args.Accepted = this.Attach(args.End);

        var host = args.End.Host;
        if (!args.Accepted
            && ReferenceEquals(host.Main, this.Host)
            && !this.floatingDocks.Exists(floating => ReferenceEquals(floating.Host, host)))
        {
            // It was made for this drag, and nobody needs it.
            host.Close();
        }
    }

    private void OnHostPlacementChanged(object? sender, EventArgs args) => this.FireLayoutChangedEvent(LayoutChangeReason.Placement);

    private void OnHostClosed(object? sender, EventArgs args)
    {
        var (host, dock) = this.floatingDocks.Find(floating => ReferenceEquals(floating.Host, sender));
        if (dock is null)
        {
            return;
        }

        using var change = this.BeginChange();

        foreach (var panel in dock.Dockables.Select(panel => panel.AsDockable()).ToList())
        {
            dock.Remove(panel, keepPlace: true);
            panel.Dispose();
        }

        this.RememberHost(host, dock);
        this.RemoveFloatingDock(dock);
        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    /// <summary>
    /// A host that is gone because all its panels were closed.
    /// </summary>
    /// <param name="Panels">The identifiers of the panels, in the order of the tabs.</param>
    /// <param name="Placement">Where the host was, in its own words.</param>
    private sealed record ClosedHost(List<string> Panels, string? Placement);
}
