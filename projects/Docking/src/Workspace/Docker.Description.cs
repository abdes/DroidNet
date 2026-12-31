// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Workspace;

/// <content>
/// The description of the arrangement, and how to come back to it.
/// </content>
public partial class Docker
{
    /// <inheritdoc/>
    public DockingLayout DescribeLayout()
    {
        List<DockingEdge> usedEdges = [];
        var centerNode = this.FindCenterNode();

        // An edge that was used later was put between the others and the document, so the way to the document meets the
        // outermost edge first.
        var path = new Stack<DockingTreeNode>();
        for (var node = centerNode; node is not null; node = node.Parent)
        {
            path.Push(node);
        }

        while (path.TryPop(out var node))
        {
            foreach (var edgeNode in new[] { node.Left, node.Right })
            {
                if (edgeNode?.Value is not EdgeGroup edge)
                {
                    continue;
                }

                var side = this.edges.First(entry => entry.Value == edge).Key;
                var content = edgeNode.Left?.Value is TrayGroup ? edgeNode.Right : edgeNode.Left;
                if (content is not null && this.Describe(content, edge.Orientation) is { } part)
                {
                    usedEdges.Add(new DockingEdge(side, part));
                }
            }
        }

        var open = this.floatingDocks.Select(entry => new FloatingPanels(
            entry.Dock.Places.Select(id => new PanelPlace(id, this.IsClosed(id) ? PanelAbsence.Closed : null)).ToList(),
            entry.Dock.ActiveDockable?.Id,
            entry.Host.Placement));
        var closed = this.closedHosts.Select(host => new FloatingPanels(
            host.Panels.Select(id => new PanelPlace(id, PanelAbsence.Closed)).ToList(),
            Shown: null,
            host.Placement));
        return new DockingLayout(usedEdges, open.Concat(closed).ToList());
    }

    /// <inheritdoc/>
    public async Task RestoreLayoutAsync(DockingLayout layout, Func<string, IDockable?> create)
    {
        ArgumentNullException.ThrowIfNull(layout);
        ArgumentNullException.ThrowIfNull(create);
        try
        {
            layout.Check();
        }
        catch (FormatException exception)
        {
            throw new ArgumentException(exception.Message, nameof(layout), exception);
        }

        // Everything that takes time or can fail comes before the first change.
        List<RestoredHost> hosts = [];
        Dictionary<string, Dockable> panels;
        try
        {
            foreach (var floating in layout.Floating)
            {
                // A host whose panels are all closed comes back with the first that is shown.
                hosts.Add(floating.ShowsAny ? await this.FindOrCreateHostAsync(floating, hosts).ConfigureAwait(true) : default);
            }

            ObjectDisposedException.ThrowIf(this.isDisposed, this);

            // Somebody may have closed a host meanwhile.
            hosts = hosts.ConvertAll(host => host.Dock is null || this.floatingDocks.Exists(entry => entry.Dock == host.Dock) ? host : default);
            panels = this.FindOrCreatePanels(layout, create);
        }
        catch
        {
            foreach (var made in hosts.Where(host => host.Dock is null))
            {
                made.Host?.Close();
            }

            throw;
        }

        this.Restore(layout, panels, hosts);
    }

    private static void ShowIn(Dock dock, string? shown)
    {
        if (dock.Dockables.FirstOrDefault(panel => string.Equals(panel.Id, shown, StringComparison.Ordinal)) is { } panel)
        {
            panel.AsDockable().IsActive = true;
        }
    }

    // Rows in a row, and columns in a column, are one.
    private static void CollectItems(DockingTreeNode node, DockGroupOrientation along, List<object> items)
    {
        var orientation = node.Value.Orientation == DockGroupOrientation.Undetermined ? along : node.Value.Orientation;
        var own = orientation == along ? items : [];
        if (node.Value is DockGroup group)
        {
            own.AddRange(group.Docks.Select(dock => dock.AsDock()).Where(dock => dock.Places.Count != 0));
        }
        else
        {
            foreach (var child in new[] { node.Left, node.Right })
            {
                if (child is not null)
                {
                    CollectItems(child, orientation, own);
                }
            }
        }

        if (own == items)
        {
            return;
        }

        if (own is [DockingTreeNode only])
        {
            CollectItems(only, along, items);
        }
        else if (own.Count == 1)
        {
            items.Add(own[0]);
        }
        else if (own.Count > 1)
        {
            items.Add(node);
        }
    }

    // A host that has one of the panels already stays. To close it and to make another one takes long, and people see it.
    private async Task<RestoredHost> FindOrCreateHostAsync(FloatingPanels floating, List<RestoredHost> taken)
    {
        var open = floating.Panels.Where(place => place.Away is null).Select(place => place.Id).ToHashSet(StringComparer.Ordinal);
        var (host, dock) = this.floatingDocks.Find(
            entry => !taken.Exists(other => other.Dock == entry.Dock) && entry.Dock.Dockables.Any(panel => open.Contains(panel.Id)));
        if (dock is null)
        {
            return this.Host.CanCreateHost ? new RestoredHost(await this.Host.CreateHostAsync(floating.Host, activate: false).ConfigureAwait(true), Dock: null) : default;
        }

        if (floating.Host is not null)
        {
            await host.MoveToAsync(floating.Host).ConfigureAwait(true);
        }

        return new RestoredHost(host, dock);
    }

    private DockingPart? Describe(DockingTreeNode node, DockGroupOrientation across, bool hasWidth = false, bool hasHeight = false)
    {
        var orientation = node.Value.Orientation == DockGroupOrientation.Undetermined ? across : node.Value.Orientation;
        hasWidth |= across == DockGroupOrientation.Horizontal;
        hasHeight |= across == DockGroupOrientation.Vertical;

        List<object> items = [];
        CollectItems(node, orientation, items);
        if (items.Count == 0)
        {
            return null;
        }

        if (items.Count == 1)
        {
            return DescribeItem(items[0], across);
        }

        hasWidth |= orientation == DockGroupOrientation.Horizontal;
        hasHeight |= orientation == DockGroupOrientation.Vertical;
        List<DockingPart> parts = [.. items.Select(item => DescribeItem(item, orientation))];
        return orientation == DockGroupOrientation.Vertical ? new DockingPart { Column = parts } : new DockingPart { Row = parts };

        // An item is a dock with places, or a node that has the other orientation and more than one item.
        DockingPart DescribeItem(object item, DockGroupOrientation around)
            => item is DockingTreeNode child
                ? this.Describe(child, around, hasWidth, hasHeight)!
                : this.DescribeDock((Dock)item, hasWidth, hasHeight);
    }

    private DockingPart DescribeDock(Dock dock, bool hasWidth, bool hasHeight) => new()
    {
        Panels = dock.Places.Select(id => new PanelPlace(id, this.AbsenceFrom(dock, id))).ToList(),
        Shown = dock.ActiveDockable?.Id,
        Width = hasWidth ? dock.Width : null,
        Height = hasHeight ? dock.Height : null,
        Minimized = dock.State == DockingState.Minimized,
    };

    private bool IsClosed(string id) => this.FindDockable(id) is not { } panel || !IsInDock(panel);

    private PanelAbsence? AbsenceFrom(Dock dock, string id)
    {
        if (dock.Dockables.Any(panel => string.Equals(panel.Id, id, StringComparison.Ordinal)))
        {
            return null;
        }

        return this.FindDockable(id)?.Owner?.State == DockingState.Floating ? PanelAbsence.Floating : PanelAbsence.Closed;
    }

    private Dictionary<string, Dockable> FindOrCreatePanels(DockingLayout layout, Func<string, IDockable?> create)
    {
        var panels = new Dictionary<string, Dockable>(StringComparer.Ordinal);
        List<Dockable> created = [];
        try
        {
            foreach (var place in layout.Edges.SelectMany(edge => edge.Content.GetPlaces()))
            {
                if (place.Away == PanelAbsence.Closed)
                {
                    continue;
                }

                var panel = this.FindDockable(place.Id);
                if (panel is null)
                {
                    panel = create(place.Id)?.AsDockable();
                    if (panel is null)
                    {
                        continue;
                    }

                    created.Add(panel);
                    if (!this.IsMine(panel) || !string.Equals(panel.Id, place.Id, StringComparison.Ordinal))
                    {
                        throw new ArgumentException($"expecting a new dockable `{place.Id}` of this docker", nameof(create));
                    }
                }

                // What the document has is not a panel, and stays.
                if (!IsInDock(panel) || panel.Owner!.CanClose)
                {
                    panels.Add(place.Id, panel);
                }
            }
        }
        catch
        {
            created.ForEach(panel => panel.Dispose());
            throw;
        }

        return panels;
    }

    private void Restore(DockingLayout layout, Dictionary<string, Dockable> panels, List<RestoredHost> hosts)
    {
        using var change = this.BeginChange();

        this.ClearArrangement(panels, [.. hosts.Select(host => host.Dock).OfType<Dock>()]);

        // The panels of the hosts that could not be made are docked in their places.
        var floating = layout.Floating
            .Where((_, index) => hosts[index].Host is not null)
            .SelectMany(dock => dock.Panels)
            .Where(place => place.Away is null)
            .Select(place => place.Id)
            .ToHashSet(StringComparer.Ordinal);

        List<Dock> minimized = [];
        foreach (var edge in layout.Edges)
        {
            this.RestoreEdge(edge, panels, floating, minimized);
        }

        minimized.ForEach(this.MinimizeDock);

        for (var index = 0; index < layout.Floating.Count; index++)
        {
            this.RestoreFloating(hosts[index], layout.Floating[index], panels);
        }

        this.InitiateLayoutRefresh(LayoutChangeReason.Docking);
    }

    private void RestoreEdge(DockingEdge edge, Dictionary<string, Dockable> panels, HashSet<string> floating, List<Dock> minimized)
    {
        var content = this.Build(edge.Content, panels, floating, minimized);
        try
        {
            if (content is not null)
            {
                var edgeNode = this.InitEdgeNode(edge.Side);
                if (edge.Side is AnchorPosition.Left or AnchorPosition.Top)
                {
                    edgeNode.AddChildRight(content, edgeNode.Value.Orientation);
                }
                else
                {
                    edgeNode.AddChildLeft(content, edgeNode.Value.Orientation);
                }

                content = null; // Dispose ownership transferred
            }
        }
        finally
        {
            content?.Dispose();
        }
    }

    // Takes everything away except the document. The panels that are needed again stay alive, and so do those that never were in
    // a dock. The floating docks that are filled again stay too, without panels.
    private void ClearArrangement(Dictionary<string, Dockable> needed, HashSet<Dock> kept)
    {
        foreach (var panel in this.dockables.Values.Where(panel => IsInDock(panel) && panel.Owner!.CanClose).ToList())
        {
            var owner = panel.Owner!.AsDock();
            owner.Remove(panel, keepPlace: false);
            if (needed.ContainsKey(panel.Id))
            {
                panel.Owner = null;
            }
            else
            {
                panel.Dispose();
            }
        }

        this.CloseFloatingDocks(kept);
        this.closedHosts.Clear();
        foreach (var dock in this.PlaceDocks().Where(dock => dock.CanClose))
        {
            this.RemoveDock(dock);
        }
    }

    private DockingTreeNode? Build(
        DockingPart part,
        Dictionary<string, Dockable> panels,
        HashSet<string> floating,
        List<Dock> minimized)
    {
        if (part.Panels is not null)
        {
            var dock = this.BuildDock(part, panels, floating);
            if (dock is null)
            {
                return null;
            }

            if (part.Minimized)
            {
                minimized.Add(dock);
            }

            return this.NewDockNode(dock);
        }

        var orientation = part.Row is not null ? DockGroupOrientation.Horizontal : DockGroupOrientation.Vertical;
        DockingTreeNode? result = null;
        foreach (var node in (part.Row ?? part.Column!).Select(child => this.Build(child, panels, floating, minimized)))
        {
            if (result is null || node is null)
            {
                result ??= node;
                continue;
            }

            var pair = new DockingTreeNode(this, new LayoutGroup(this));
            pair.AddChildLeft(result, orientation);
            pair.AddChildRight(node, orientation);
            result = pair;
        }

        return result;
    }

    // Makes a dock again, with the places of the panels that exist or are closed. A panel that cannot be made has none.
    private ToolDock? BuildDock(DockingPart part, Dictionary<string, Dockable> panels, HashSet<string> floating)
    {
        var places = part.Panels!.Where(place => place.Away == PanelAbsence.Closed || panels.ContainsKey(place.Id)).ToList();
        if (places.Count == 0)
        {
            return null;
        }

        var dock = this.CreateDock<ToolDock>();
        dock.SetPlaces(places.Select(place => place.Id));
        foreach (var place in places.Where(place => place.Away != PanelAbsence.Closed && !floating.Contains(place.Id)))
        {
            dock.Return(panels[place.Id]);
        }

        ShowIn(dock, part.Shown);
        dock.SetSize(new Width(part.Width), new Height(part.Height));
        dock.Docker = this;
        dock.State = DockingState.Pinned;
        return dock;
    }

    // Shows the panels of a host again, and keeps the places of those that were closed in it. Without a host, only these are left.
    private void RestoreFloating(RestoredHost restored, FloatingPanels floating, Dictionary<string, Dockable> panels)
    {
        var host = restored.Host;
        var present = floating.Panels.Where(place => place.Away is null && panels.ContainsKey(place.Id)).Select(place => panels[place.Id]).ToList();
        if (host is null || present.Count == 0)
        {
            if (restored.Dock is not null)
            {
                this.RemoveFloatingDock(restored.Dock);
            }

            host?.Close();
            List<string> closed = [.. floating.Panels.Where(place => place.Away is PanelAbsence.Closed).Select(place => place.Id)];
            if (closed.Count != 0)
            {
                this.closedHosts.Add(new ClosedHost(closed, floating.Host));
            }

            return;
        }

        Dock dock;
        if (restored.Dock is null)
        {
            dock = this.AddFloatingDock(host);
        }
        else
        {
            // The docks are in the order of the layout afterwards.
            dock = restored.Dock;
            _ = this.floatingDocks.Remove((host, dock));
            this.floatingDocks.Add((host, dock));
        }

        dock.SetPlaces(floating.Panels.Where(place => place.Away is PanelAbsence.Closed || panels.ContainsKey(place.Id)).Select(place => place.Id));
        present.ForEach(dock.Return);
        ShowIn(dock, floating.Shown);
    }

    /// <summary>
    /// The host for a floating dock of a layout.
    /// </summary>
    /// <param name="Host">The host, or <see langword="null"/> when there is none.</param>
    /// <param name="Dock">The dock that it shows already, or <see langword="null"/> when the host is new.</param>
    private readonly record struct RestoredHost(IDockingHost? Host, Dock? Dock);
}
