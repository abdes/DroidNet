// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>Placement in a docking workspace window: documents go to its document area, panels are its dockables.</summary>
/// <param name="area">The window's document area.</param>
/// <param name="docker">The window's docker.</param>
/// <param name="contributions">The window's panels, which keep the titles their features set.</param>
/// <param name="panelRoutes">The routes of the window's panels, through which a closed one is opened again.</param>
/// <param name="layouts">The window's layouts, which know where a panel stands that never was open.</param>
public sealed class DockingPlacementService(IDocumentArea area, IDocker docker, ContributionRegistry contributions, PanelRoutes panelRoutes, WorkspaceLayouts layouts) : IPlacementService
{
    /// <inheritdoc/>
    public Task<DocumentPlacement> OpenDocumentAsync(AssetPath asset, WindowPlacement placement = WindowPlacement.Current, CancellationToken cancellationToken = default)
        => area.OpenAsync(asset, cancellationToken);

    /// <inheritdoc/>
    /// <remarks>
    ///     A closed panel comes back as it was, docked or floating, with the view model the window kept; a minimized
    ///     panel's dock is pinned; one that floats stays where it is; and the panel becomes the active one of its dock.
    /// </remarks>
    public async Task<bool> ShowPanelAsync(string panelId, WindowPlacement placement = WindowPlacement.Current)
    {
        ArgumentException.ThrowIfNullOrEmpty(panelId);
        if (docker.FindDockable(panelId) is null
            && (contributions.FindPanel(panelId) is not { } panel || !await panelRoutes.OpenAsync(panelId, panel.ViewModelType).ConfigureAwait(true)))
        {
            return false;
        }

        if (docker.FindDockable(panelId) is not { } dockable)
        {
            return false;
        }

        await layouts.ShowAsync(dockable).ConfigureAwait(true);
        return dockable.Owner is not null;
    }

    /// <inheritdoc/>
    public async Task<bool> ShowPanelsAsync(IReadOnlyList<string> panelIds, WindowPlacement placement = WindowPlacement.Current)
    {
        ArgumentNullException.ThrowIfNull(panelIds);
        var dockables = panelIds.Select(docker.FindDockable).ToArray();
        for (var index = 0; index < dockables.Length - 1; index++)
        {
            if (dockables[index] is { } earlier && dockables.Skip(index + 1).Any(later => later is not null && ReferenceEquals(later.Owner, earlier.Owner)))
            {
                this.MoveToOwnDock(earlier);
            }
        }

        var shown = true;
        foreach (var panelId in panelIds)
        {
            shown &= await this.ShowPanelAsync(panelId, placement).ConfigureAwait(true);
        }

        return shown;
    }

    /// <inheritdoc/>
    public void SetPanelTitle(string panelId, string title)
    {
        ArgumentException.ThrowIfNullOrEmpty(panelId);
        contributions.SetTitle(panelId, title);
        if (docker.FindDockable(panelId) is { } dockable)
        {
            dockable.Title = title;
        }
    }

    private void MoveToOwnDock(Dockable dockable)
    {
        var anchor = new Anchor(AnchorPosition.Right);
        try
        {
            docker.Move(new[] { dockable }, anchor);
            anchor = null;
        }
        finally
        {
            anchor?.Dispose();
        }
    }
}
