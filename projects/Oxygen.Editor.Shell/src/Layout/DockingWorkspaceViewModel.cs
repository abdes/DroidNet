// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using System.Reactive.Linq;
using CommunityToolkit.Mvvm.ComponentModel;
using DroidNet.Composition;
using DroidNet.Docking;
using DroidNet.Routing;
using DroidNet.Routing.Events;
using DroidNet.Routing.WinUI;
using DryIoc;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Oxygen.Editor.Routing;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Palette;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
///     Base ViewModel for managing the docking workspace.
/// </summary>
/// <param name="router">
///     The parent router, will only be used for navigation out of the workspace. A local router will be created and used for local navigation inside the workspace.
/// </param>
/// <param name="loggerFactory">
///     Optional factory for creating loggers. If provided, enables detailed logging of the recognition process. If <see langword="null"/>, logging is disabled.
/// </param>
public abstract partial class DockingWorkspaceViewModel(
    IRouter router,
    ILoggerFactory? loggerFactory = null)
    : ObservableObject, IRoutingAware, IOutletContainer, IDisposable
{
    private readonly ILogger logger = loggerFactory?.CreateLogger<DockingWorkspaceViewModel>() ?? NullLogger<DockingWorkspaceViewModel>.Instance;

    private ContributionRegistry? contributions;
    private IDisposable? localRouterEventsSub;
    private bool disposed;

    private IActiveRoute? activeRoute;

    /// <summary>
    /// Gets the Docker instance.
    /// </summary>
    public IDocker? Docker { get; private set; }

    /// <summary>
    /// Gets the docks of the workspace, which its view shows.
    /// </summary>
    public WorkspaceDocks? Docks { get; private set; }

    /// <summary>
    ///     Gets the commands of the workspace's window, which its frame binds to keys, once the workspace is set up.
    /// </summary>
    public ICommandService? Commands { get; private set; }

    /// <summary>Gets the command palette of the workspace's window, once the workspace is set up.</summary>
    public PaletteViewModel? Palette { get; private set; }

    /// <summary>
    /// Gets the name of the center outlet.
    /// </summary>
    protected abstract string CenterOutletName { get; }

    /// <summary>
    /// Gets the ViewModel instance.
    /// </summary>
    protected abstract object ThisViewModel { get; }

    /// <inheritdoc/>
    public virtual async Task OnNavigatedToAsync(IActiveRoute route, INavigationContext navigationContext)
    {
        var window = navigationContext.NavigationTarget as Window
            ?? throw new InvalidOperationException("A docking workspace shows only as the content of a window.");
        var context = new LocalRouterContext(navigationContext.NavigationTarget)
        {
            ParentRouter = router,
            RootViewModel = this.ThisViewModel,
        };

        // The window's scope belongs to its owner, which disposes it, awaited, when the window's session closes.
        var resolver = this.CreateWindowScope(window.AppWindow.Id, this.CreateWindowModules(context)).Resolver;
        this.Docker = resolver.Resolve<IDocker>();
        this.Docks = resolver.Resolve<WorkspaceDocks>();

        // It follows the docker and the router from here on.
        _ = resolver.Resolve<DockingWorkspaceLayout>();
        this.Commands = resolver.Resolve<ICommandService>();
        this.Palette = resolver.Resolve<PaletteViewModel>();
        this.contributions = resolver.Resolve<ContributionRegistry>();
        this.OnWindowScopeOpened(resolver);

        var localRouter = resolver.Resolve<IRouter>();
        this.localRouterEventsSub = localRouter.Events.OfType<ActivationStarted>()
            .Subscribe(
                @event => this.activeRoute = @event.Context.State?.RootNode ?? throw new InvalidOperationException("bad local router state"));

        await this.OpenLayoutAsync(resolver.Resolve<WorkspaceLayouts>()).ConfigureAwait(true);
    }

    /// <inheritdoc/>
    public void LoadContent(object viewModel, OutletName? outletName = null)
    {
        if (outletName?.IsPrimary != false)
        {
            throw new InvalidOperationException($"illegal outlet name {outletName} used for a dockable; cannot be null or `{OutletName.Primary}`.");
        }

        if (outletName == this.CenterOutletName)
        {
            this.LoadCenterDock(viewModel);
        }
        else
        {
            // Any other name is interpreted as the dockable ID
            this.LoadDockable(viewModel, outletName);
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    /// <summary>
    /// Releases the unmanaged resources used by the <see cref="DockingWorkspaceViewModel"/> and optionally releases
    /// the managed resources.
    /// </summary>
    /// <param name="disposing">
    /// <see langword="true"/> to release both managed and unmanaged resources; <see langword="false"/>
    /// to release only unmanaged resources.
    /// </param>
    protected virtual void Dispose(bool disposing)
    {
        if (this.disposed)
        {
            return;
        }

        if (disposing)
        {
            // The docker disposes the panels, with the window's scope.
            this.localRouterEventsSub?.Dispose();
            this.contributions = null;
        }

        this.disposed = true;
    }

    /// <summary>
    /// Opens the layout that the workspace starts with.
    /// </summary>
    /// <param name="layouts">The layouts of the workspace's window.</param>
    /// <returns>A task that completes when the panels are in their places.</returns>
    protected abstract Task OpenLayoutAsync(WorkspaceLayouts layouts);

    /// <summary>
    /// Creates the workspace window's scope from its modules, with the window's id registered in it, under the scope
    /// that owns the window and disposes its scope.
    /// </summary>
    /// <param name="window">The workspace window.</param>
    /// <param name="modules">The window's modules, in registration and activation order.</param>
    /// <returns>The window's scope.</returns>
    protected abstract ScopeHandle CreateWindowScope(WindowId window, IReadOnlyList<IScopeModule<IWindowLayer>> modules);

    /// <summary>
    /// Creates the modules of the workspace window's scope: its router over its routes and the local router context,
    /// its docking, and what the window shows.
    /// </summary>
    /// <param name="context">The window's local router context.</param>
    /// <returns>The window's modules, in registration and activation order.</returns>
    protected abstract IReadOnlyList<IScopeModule<IWindowLayer>> CreateWindowModules(LocalRouterContext context);

    /// <summary>
    /// Called once the workspace window's scope is open, with every module registered and activated.
    /// </summary>
    /// <param name="window">The resolver of the window's scope.</param>
    protected abstract void OnWindowScopeOpened(IResolver window);

    private void LoadCenterDock(object viewModel)
    {
        Debug.Assert(this.Docker is not null, "docker should be setup by now");

        // Another layout has another URL, and activates every route again. What is open stays.
        if (this.Docker.FindDockable(this.CenterOutletName) is not null)
        {
            return;
        }

        CenterDock centerDock;
        try
        {
            centerDock = this.Docker.CreateDock<CenterDock>();
            var dockable = this.Docker.CreateDockable<Dockable>(this.CenterOutletName);
            dockable.ViewModel = viewModel;
            centerDock.AdoptDockable(dockable);
        }
        catch (Exception ex)
        {
            throw new ContentLoadingException($"could not create the center dock and its dockable to load content for route `{this.activeRoute!.Config.Path}`", ex)
            {
                OutletName = this.CenterOutletName,
                ViewModel = viewModel,
            };
        }

        var anchor = new Anchor(AnchorPosition.Center);
        try
        {
            this.Docker.Dock(centerDock, anchor);
            anchor = null; // Disposal ownership is transferred
        }
        finally
        {
            anchor?.Dispose();
        }

        this.LogRendererLoaded(viewModel);
    }

    private void LoadDockable(object viewModel, string dockableId)
    {
        Debug.Assert(this.Docker is not null, "docker should be setup by now");

        if (this.Docker.FindDockable(dockableId) is not null)
        {
            return;
        }

        // It has no place yet: the layout is restored when all panels are there, and a panel that is opened alone is shown then.
        try
        {
            var dockable = this.Docker.CreateDockable<Dockable>(dockableId);
            dockable.ViewModel = viewModel;
            if (this.contributions?.TitleOf(dockableId) is { } title)
            {
                dockable.Title = title;
            }

            this.LogDockableLoaded(dockableId, viewModel);
        }
        catch (Exception ex)
        {
            throw new ContentLoadingException($"an exception occurred while loading content for route `{this.activeRoute!.Config.Path}`", ex)
            {
                OutletName = dockableId,
                ViewModel = viewModel,
            };
        }
    }
}
