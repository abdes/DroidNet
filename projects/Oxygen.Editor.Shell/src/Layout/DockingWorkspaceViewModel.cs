// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using System.Reactive.Disposables;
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

    private readonly List<RoutedDockable> deferredDockables = [];

    private ContributionRegistry? contributions;
    private CompositeDisposable? localRouterEventsSub;
    private bool disposed;
    private bool isArranged;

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
        this.localRouterEventsSub = new CompositeDisposable(
            localRouter.Events.OfType<ActivationComplete>()
                .Subscribe(
                    activated => _ = this.PlaceDocksAsync()),
            localRouter.Events.OfType<ActivationStarted>()
                .Subscribe(
                    @event => this.activeRoute = @event.Context.State?.RootNode ?? throw new InvalidOperationException("bad local router state")));

        await this.OnInitialNavigationAsync(context).ConfigureAwait(true);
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
            this.deferredDockables.Clear();
            this.localRouterEventsSub?.Dispose();
            this.contributions = null;
        }

        this.disposed = true;
    }

    /// <summary>
    /// Called during initial navigation to perform any necessary setup.
    /// </summary>
    /// <param name="context">The local router context.</param>
    /// <returns>A task representing the asynchronous operation.</returns>
    protected abstract Task OnInitialNavigationAsync(ILocalRouterContext context);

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

        // From the dockable corresponding ActiveRoute, we get the parameters
        // and reconstruct the dockable.Docking will be deferred, as we can only
        // do the docking once all dockables have been loaded.
        try
        {
            var dockableActiveRoute = this.activeRoute!.Children.First(c => c.Outlet == dockableId);
            var dockable = this.Docker.CreateDockable<RoutedDockable>(dockableId, dockableActiveRoute);
            if (this.contributions?.TitleOf(dockableId) is { } title)
            {
                dockable.Title = title;
            }

            this.deferredDockables.Add(dockable);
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

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "any exception is not fatal, we just continue with other docks")]
    private async Task PlaceDocksAsync()
    {
        Debug.Assert(this.Docker is not null, "docker should be setup by now");

        // Called when activation is complete. The dockables the navigation's activated routes loaded are created but
        // not docked: all of them for a full navigation, which builds the docking tree, and those a partial
        // navigation added, such as a closed panel shown again, which dock into the tree already built.
        if (this.deferredDockables.Count == 0)
        {
            return;
        }

        // Those at an edge come first, so that the others find the panel they are docked relative to.
        var ordered = this.deferredDockables.OrderBy(static dockable => dockable.DeferredDockingInfo.AnchorId is not null).ToList();
        this.deferredDockables.Clear();

        try
        {
            foreach (var dockable in ordered)
            {
                try
                {
                    await this.PlaceDockableAsync(dockable).ConfigureAwait(true);
                    this.LogDockableLoaded(dockable.Id, dockable.ViewModel!);
                }
                catch (Exception ex)
                {
                    // Log an error and continue with the other docks
                    this.LogDockablePlacementError(this.activeRoute!.Config.Path, ex.Message);
                }
            }
        }
        finally
        {
            this.Docker.DumpWorkspace();
            if (!this.isArranged)
            {
                // Nobody has used a panel of the first arrangement yet.
                this.isArranged = true;
                this.Docker.Use(dock: null);
            }
        }
    }

    private async Task PlaceDockableAsync(RoutedDockable dockable)
    {
        Debug.Assert(this.Docker is not null, "docker should be setup by now");

        var dockingInfo = dockable.DeferredDockingInfo;

        // The panel that it is docked relative to has been placed already, or its ID is wrong.
        var relativeTo = dockingInfo.AnchorId is null ? null : this.Docker.FindDockable(dockingInfo.AnchorId);
        var position = dockingInfo.Position;
        if (relativeTo is null && dockingInfo.AnchorId is not null)
        {
            this.LogInvalidRelativeDocking(dockable.Id, dockingInfo.AnchorId);
            position = position is AnchorPosition.With or AnchorPosition.Center ? AnchorPosition.Left : position;
        }

        // A panel that was closed before comes back as it was, docked or floating. The anchor is for the others.
        Task shown;
        var anchor = new Anchor(position, relativeTo);
        try
        {
            shown = this.Docker.ShowAsync(dockable, anchor);
            anchor = null; // Disposal ownership is transferred
        }
        finally
        {
            anchor?.Dispose();
        }

        await shown.ConfigureAwait(true);
        if (dockingInfo.IsMinimized && dockable.Owner is { State: DockingState.Pinned } dock)
        {
            this.Docker.MinimizeDock(dock);
        }
    }
}
