// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using DroidNet.Routing;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>The routes of a workspace window's panels: a panel has one as long as it is open.</summary>
/// <param name="router">The window's router.</param>
/// <param name="context">The window's navigation context, whose state holds the panel routes.</param>
/// <param name="docker">The window's docker, which has the open panels, and the places of the closed ones.</param>
/// <remarks>
///     A panel's view model comes through its route and is retained by the window, so an opened panel has the one it had
///     before. Where it stands is not the route's: the docker keeps the place of a closed panel.
/// </remarks>
public sealed class PanelRoutes(IRouter router, INavigationContext context, IDocker docker) : IDisposable
{
    // One change at a time: a panel can be opened again before the route it had is gone.
    private readonly SemaphoreSlim gate = new(1, 1);

    /// <summary>Removes the routes of the panels that were closed.</summary>
    /// <returns>A task that completes when they are gone.</returns>
    public async Task RemoveClosedAsync()
    {
        await this.gate.WaitAsync().ConfigureAwait(true);
        try
        {
            await this.RemoveClosedCoreAsync().ConfigureAwait(true);
        }
        finally
        {
            _ = this.gate.Release();
        }
    }

    /// <summary>Opens the panels of a URL. Those that are open already stay.</summary>
    /// <param name="url">The URL, which has a route for each panel.</param>
    /// <returns>A task that completes when the panels are there.</returns>
    public async Task OpenAllAsync(string url)
    {
        await this.gate.WaitAsync().ConfigureAwait(true);
        try
        {
            await router.NavigateAsync(url).ConfigureAwait(true);
        }
        finally
        {
            _ = this.gate.Release();
        }
    }

    /// <summary>Opens a panel that has no dockable, through a new route.</summary>
    /// <param name="panelId">The panel's identity, which is the outlet of its route.</param>
    /// <param name="viewModelType">The type of the panel's view model.</param>
    /// <returns><see langword="true"/> when the panel is open.</returns>
    public async Task<bool> OpenAsync(string panelId, Type viewModelType)
    {
        ArgumentException.ThrowIfNullOrEmpty(panelId);
        ArgumentNullException.ThrowIfNull(viewModelType);

        await this.gate.WaitAsync().ConfigureAwait(true);
        try
        {
            await this.RemoveClosedCoreAsync().ConfigureAwait(true);
            if (docker.FindDockable(panelId) is null)
            {
                await this.ChangeAsync(
                    [
                        new RouteChangeItem
                        {
                            ChangeAction = RouteChangeAction.Add,
                            Outlet = panelId,
                            ViewModelType = viewModelType,
                            Parameters = new Parameters(),
                        },
                    ]).ConfigureAwait(true);
            }

            return docker.FindDockable(panelId) is not null;
        }
        finally
        {
            _ = this.gate.Release();
        }
    }

    /// <inheritdoc/>
    public void Dispose() => this.gate.Dispose();

    private Task RemoveClosedCoreAsync()
    {
        var closed = context.State?.RootNode.Children
            .Where(route => docker.FindDockable(route.Outlet) is null)
            .Select(static route => new RouteChangeItem { ChangeAction = RouteChangeAction.Delete, Outlet = route.Outlet })
            .ToList();
        return closed is { Count: > 0 } ? this.ChangeAsync(closed) : Task.CompletedTask;
    }

    // Before the window's first navigation there is no route to change.
    private Task ChangeAsync(List<RouteChangeItem> changes)
        => context.State?.RootNode is { } window
            ? router.NavigateAsync(changes, new PartialNavigation { RelativeTo = window })
            : Task.CompletedTask;
}
