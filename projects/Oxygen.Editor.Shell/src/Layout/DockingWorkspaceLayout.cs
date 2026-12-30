// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Layouts.GridFlow;
using DroidNet.Hosting.WinUI;
using DroidNet.Routing;
using DroidNet.Routing.Events;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// Lays out the docks of a workspace window whenever their arrangement changes, and removes the routes of the panels that were
/// closed.
/// </summary>
public sealed partial class DockingWorkspaceLayout : IDisposable
{
    private readonly HostingContext hosting;
    private readonly IDocker docker;
    private readonly PanelRoutes panelRoutes;
    private readonly GridFlowLayout layout;
    private readonly ILogger logger;
    private readonly IDisposable routerEvents;
    private bool isNavigating;
    private bool isOutdated;
    private bool isDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockingWorkspaceLayout"/> class.
    /// </summary>
    /// <param name="hosting">The hosting context of the application, which has the UI thread.</param>
    /// <param name="router">The window's router, whose navigations open and close panels.</param>
    /// <param name="docker">The window's docker.</param>
    /// <param name="dockViewFactory">Makes the views of the docks.</param>
    /// <param name="panelRoutes">The routes of the window's panels.</param>
    /// <param name="loggerFactory">The logger factory, if there is one.</param>
    public DockingWorkspaceLayout(
        HostingContext hosting,
        IRouter router,
        IDocker docker,
        IDockViewFactory dockViewFactory,
        PanelRoutes panelRoutes,
        ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(router);
        ArgumentNullException.ThrowIfNull(docker);

        this.logger = loggerFactory?.CreateLogger<DockingWorkspaceLayout>() ?? NullLogger<DockingWorkspaceLayout>.Instance;
        this.hosting = hosting;
        this.docker = docker;
        this.panelRoutes = panelRoutes;
        this.layout = new GridFlowLayout(dockViewFactory);

        this.routerEvents = router.Events.Subscribe(this.OnRouterEvent);
        docker.LayoutChanged += this.OnLayoutChanged;
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.isDisposed = true;
        this.routerEvents.Dispose();
        this.docker.LayoutChanged -= this.OnLayoutChanged;
    }

    // A navigation can open many panels. They are laid out once, when it has ended.
    private void OnRouterEvent(RouterEvent routerEvent)
    {
        if (routerEvent is NavigationStart)
        {
            this.isNavigating = true;
        }
        else if (routerEvent is NavigationEnd or NavigationError)
        {
            this.isNavigating = false;
            if (this.isOutdated)
            {
                this.Update();
            }
        }
    }

    private void OnLayoutChanged(object? sender, LayoutChangedEventArgs args)
    {
        if (args.Reason is not LayoutChangeReason.Docking)
        {
            return;
        }

        this.isOutdated = true;
        if (!this.isNavigating)
        {
            this.Update();
        }
    }

    private void Update()
    {
        this.isOutdated = false;
        this.docker.Layout(this.layout);

        // Later, because a navigation can still be ending.
        _ = this.hosting.Dispatcher.TryEnqueue(this.RemoveClosedRoutes);
    }

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Nobody awaits it, and a route that is left is removed with the next change")]
    private async void RemoveClosedRoutes()
    {
        if (this.isDisposed)
        {
            return;
        }

        try
        {
            await this.panelRoutes.RemoveClosedAsync().ConfigureAwait(true);
        }
        catch (Exception exception)
        {
            this.LogRoutesNotRemoved(exception);
        }
    }
}
