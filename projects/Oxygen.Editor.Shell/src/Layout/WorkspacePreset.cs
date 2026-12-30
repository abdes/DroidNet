// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Workspace;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// The first layout of a kind of document, with its name: where each panel stands until somebody moves it. A panel that it does not
/// name is closed.
/// </summary>
/// <param name="Name">The name of the layout.</param>
/// <param name="Panels">The places. A panel comes after the one that its place is meant of.</param>
public sealed record WorkspacePreset(string Name, IReadOnlyList<PresetPanel> Panels)
{
    /// <summary>Describes the arrangement.</summary>
    /// <returns>The description, which a docker restores as any other.</returns>
    public DockingLayout CreateLayout()
    {
        // The docker shows nothing. It only knows what an arrangement is.
        using var docker = new Docker(new FixedDockingHost(static _ => { }));
        foreach (var place in this.Panels)
        {
            var panel = docker.CreateDockable<Dockable>(place.Id);

            // It is done at once, because nothing floats.
            _ = this.ShowAsync(docker, panel);
            if (place.Minimized)
            {
                docker.MinimizeDock(panel.Owner!);
            }
        }

        return docker.DescribeLayout();
    }

    /// <summary>Shows a panel: where it was, or else where it stands at first.</summary>
    /// <param name="docker">The docker of the panel.</param>
    /// <param name="panel">The panel.</param>
    /// <returns>A task that completes when the panel shows.</returns>
    internal Task ShowAsync(IDocker docker, Dockable panel)
    {
        if (panel.Owner is not null || this.Find(panel.Id) is not { } place)
        {
            return docker.ShowAsync(panel);
        }

        // Without a neighbour, the panel stands where the neighbour would.
        var neighbour = this.FindNeighbour(docker, place);
        while (neighbour is null && place.Of is { } missing && this.Find(missing) is { } other)
        {
            place = other;
            neighbour = this.FindNeighbour(docker, place);
        }

        panel.PreferredWidth = place.Width is { } width ? new Width(width) : new Width();
        panel.PreferredHeight = place.Height is { } height ? new Height(height) : new Height();
        var anchor = new Anchor(place.Side, neighbour);
        try
        {
            var shown = docker.ShowAsync(panel, anchor);
            anchor = null; // The docker owns it now
            return shown;
        }
        finally
        {
            anchor?.Dispose();
        }
    }

    private PresetPanel? Find(string id) => this.Panels.FirstOrDefault(place => string.Equals(place.Id, id, StringComparison.Ordinal));

    // The panel that a place is meant of, or another one of the same tabs when that one is closed.
    private Dockable? FindNeighbour(IDocker docker, PresetPanel place)
        => place.Of is not { } id
            ? null
            : this.Panels
                .Where(other => string.Equals(other.Id, id, StringComparison.Ordinal)
                    || (other.Side is AnchorPosition.With && string.Equals(other.Of, id, StringComparison.Ordinal)))
                .Select(other => docker.FindDockable(other.Id))
                .FirstOrDefault(static panel => panel?.Owner is not null);
}
