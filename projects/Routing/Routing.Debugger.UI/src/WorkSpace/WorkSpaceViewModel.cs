// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using CommunityToolkit.Mvvm.ComponentModel;
using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Layouts.GridFlow;
using DroidNet.Docking.Workspace;
using DroidNet.Hosting.WinUI;
using DroidNet.Routing.Events;
using DroidNet.Routing.WinUI;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;

namespace DroidNet.Routing.Debugger.UI.WorkSpace;

/// <summary>
/// The ViewModel for the docking workspace.
/// </summary>
public partial class WorkSpaceViewModel : ObservableObject, IOutletContainer, IRoutingAware, IDisposable
{
    private readonly ILogger logger;
    private readonly IRouter router;
    private readonly DispatcherQueue dispatcherQueue;
    private readonly Docker docker;
    private readonly GridFlowLayout layout;
    private readonly IDisposable routerEventsSub;

    private IActiveRoute? activeRoute;
    private bool disposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="WorkSpaceViewModel"/> class.
    /// </summary>
    /// <param name="hostingContext">The hosting context for the application.</param>
    /// <param name="router">The router instance used for navigation and event handling.</param>
    /// <param name="dockViewFactory">The factory for creating dock views.</param>
    /// <param name="createHost">Makes the host of the docks.</param>
    /// <param name="loggerFactory">The factory for creating loggers. If null, a default logger will be used.</param>
    public WorkSpaceViewModel(HostingContext hostingContext, IRouter router, IDockViewFactory dockViewFactory, CreateDockingHost createHost, ILoggerFactory? loggerFactory)
    {
        this.logger = loggerFactory?.CreateLogger<WorkSpaceViewModel>() ?? NullLogger<WorkSpaceViewModel>.Instance;

        this.router = router;
        this.dispatcherQueue = hostingContext.Dispatcher;
        this.docker = new Docker(createHost(content => this.Content = content));
        this.layout = new GridFlowLayout(dockViewFactory);

        this.routerEventsSub = router.Events.OfType<ActivationComplete>()
            .Subscribe(
                @event =>
                {
                    this.LogActivationComplete(@event.Context.State?.RootNode);
                    _ = this.dispatcherQueue.TryEnqueue(() => this.OnActivated(@event));
                });
    }

    /// <summary>
    /// Gets the docks, once they are laid out.
    /// </summary>
    [ObservableProperty]
    public partial UIElement? Content { get; private set; }

    /// <inheritdoc/>
    public void LoadContent(object viewModel, OutletName? outletName = null)
    {
        if (outletName?.IsPrimary != false)
        {
            throw new InvalidOperationException(
                $"illegal outlet name {outletName} used for a dockable; cannot be null or `{OutletName.Primary}`.");
        }

        if (outletName == DebuggerConstants.AppOutletName)
        {
            this.LoadApp(viewModel);
        }
        else
        {
            // Any other name is interpreted as the dockable ID
            this.LoadDockable(viewModel, outletName);
        }
    }

    /// <inheritdoc/>
    public Task OnNavigatedToAsync(IActiveRoute route, INavigationContext navigationContext)
    {
        this.activeRoute = route;
        return Task.CompletedTask;
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    /// <summary>
    /// Releases the unmanaged resources used by the <see cref="WorkSpaceViewModel"/> and optionally releases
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
            this.routerEventsSub.Dispose();
            this.docker.LayoutChanged -= this.OnLayoutChanged;
            this.docker.Dispose();
        }

        this.disposed = true;
    }

#pragma warning disable SA1204 // Static elements should appear before instance elements

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Application outlet populated with ViewModel: {ViewModel}")]
    private static partial void LogAppLoaded(ILogger logger, object viewModel);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Dockable outlet `{Outlet}` populated with ViewModel: {ViewModel}")]
    private static partial void LogDockableLoaded(ILogger logger, OutletName outlet, object viewModel);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "Dockable with ID `{DockableId}` trying to dock relative to unknown ID `{RelativeToId}`")]
    private static partial void LogInvalidRelativeDocking(ILogger logger, string dockableId, string relativeToId);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "An error occurred while loading content for route `{Path}`: {ErrorMessage}")]
    private static partial void LogDockablePlacementError(ILogger logger, string? path, string errorMessage);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Activation complete for route `{Path}`")]
    private static partial void LogActivationComplete(ILogger logger, string? path);

    private void LogActivationComplete(IActiveRoute? route)
        => LogActivationComplete(this.logger, route?.ToString());

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Docking workspace active route is: `{Path}`")]
    private static partial void LogMyActiveRoute(ILogger logger, string? path);

    private void LogMyActiveRoute(IActiveRoute? route)
        => LogMyActiveRoute(this.logger, route?.ToString());

#pragma warning restore SA1204 // Static elements should appear before instance elements

    private void OnActivated(ActivationComplete completed)
    {
        if (this.disposed)
        {
            return;
        }

        // The workspace is a child of the shell, which is a child of the root node.
        this.activeRoute = completed.Context.State!.RootNode.Children.First().Children.First();
        this.LogMyActiveRoute(this.activeRoute);
        if (completed.Options is not FullNavigation)
        {
            return;
        }

        // All the changes are laid out at once.
        this.docker.LayoutChanged -= this.OnLayoutChanged;
        this.Arrange();

        // Nobody has used a panel since.
        this.docker.Use(dock: null);
        this.docker.Layout(this.layout);
        this.docker.LayoutChanged += this.OnLayoutChanged;
    }

    private void OnLayoutChanged(object? sender, LayoutChangedEventArgs args)
    {
        if (args.Reason is LayoutChangeReason.Docking)
        {
            this.docker.Layout(this.layout);
            _ = this.dispatcherQueue.TryEnqueue(this.RemoveClosedRoutes);
        }
    }

    // A panel has a route as long as it is open. Where it stands is not the route's.
    private void RemoveClosedRoutes()
    {
        var closed = this.activeRoute!.Children
            .Where(route => this.docker.FindDockable(route.Outlet) is null)
            .Select(route => new RouteChangeItem { ChangeAction = RouteChangeAction.Delete, Outlet = route.Outlet })
            .ToList();
        if (closed.Count != 0 && !this.disposed)
        {
            // The router tells its failures with its events.
            _ = this.router.NavigateAsync(closed, new PartialNavigation { RelativeTo = this.activeRoute });
        }
    }

    private void LoadApp(object viewModel)
    {
        if (this.docker.FindDockable(DebuggerConstants.AppOutletName)?.Owner is ApplicationDock shown)
        {
            shown.ApplicationViewModel = viewModel;
            LogAppLoaded(this.logger, viewModel);
            return;
        }

        var applicationDock = this.docker.CreateDock<ApplicationDock>();

        // Dock at the center
        var dockable = this.docker.CreateDockable<Dockable>(DebuggerConstants.AppOutletName);
        dockable.ViewModel = viewModel;
        applicationDock.AdoptDockable(dockable);

        var anchor = new Anchor(AnchorPosition.Center);
        try
        {
            this.docker.Dock(applicationDock, anchor);
            anchor = null; // Disposal ownership is transferred
        }
        finally
        {
            anchor?.Dispose();
        }

        LogAppLoaded(this.logger, viewModel);
    }

    private void LoadDockable(object viewModel, string dockableId)
    {
        try
        {
            // The route says where the panel stands, and is known when the activation is complete.
            var dockable = this.docker.FindDockable(dockableId) ?? this.docker.CreateDockable<RoutedDockable>(dockableId);
            dockable.ViewModel = viewModel;
        }
        catch (Exception ex)
        {
            throw new ContentLoadingException(
                $"an exception occurred while loading content for route `{this.activeRoute!.Config.Path}`",
                ex)
            {
                OutletName = dockableId,
                ViewModel = viewModel,
            };
        }
    }

    // A URL that is navigated to arranges all the panels, whatever a person has done with them before.
    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Design",
        "CA1031:Do not catch general exception types",
        Justification = "any exception is not fatal, we just continue with other docks")]
    private void Arrange()
    {
        var routes = this.activeRoute!.Children.ToDictionary(route => (string)route.Outlet, StringComparer.Ordinal);
        List<RoutedDockable> panels = [];
        foreach (var panel in this.docker.Dockables.OfType<RoutedDockable>().ToList())
        {
            if (routes.TryGetValue(panel.Id, out var route))
            {
                panel.Follow(route);
                panels.Add(panel);
            }
            else
            {
                this.docker.Close(panel);
            }
        }

        // Those at an edge come first, in the order of the URL, so that the others find the panel they are docked relative to.
        var order = routes.Keys.ToList();
        foreach (var panel in panels.OrderBy(panel => panel.DeferredDockingInfo.AnchorId is not null).ThenBy(panel => order.IndexOf(panel.Id)))
        {
            try
            {
                this.PlaceDockable(panel);
                LogDockableLoaded(this.logger, panel.Id, panel.ViewModel!);
            }
            catch (Exception ex)
            {
                // Log an error and continue with the other docks
                LogDockablePlacementError(this.logger, this.activeRoute.Config.Path, ex.Message);
            }
        }

        this.docker.DumpWorkspace();
    }

    private void PlaceDockable(RoutedDockable dockable)
    {
        var dockingInfo = dockable.DeferredDockingInfo;

        // The panel that it is docked relative to has been placed already, or its ID is wrong.
        var relativeTo = dockingInfo.AnchorId is null ? null : this.docker.FindDockable(dockingInfo.AnchorId);
        var position = dockingInfo.Position;
        if (relativeTo is null && dockingInfo.AnchorId is not null)
        {
            LogInvalidRelativeDocking(this.logger, dockable.Id, dockingInfo.AnchorId);
            position = position is AnchorPosition.With or AnchorPosition.Center ? AnchorPosition.Left : position;
        }

        var anchor = new Anchor(position, relativeTo);
        try
        {
            if (dockable.Owner is null)
            {
                var dock = this.docker.CreateDock<ToolDock>();
                dock.AdoptDockable(dockable);
                this.docker.Dock(dock, anchor);
            }
            else
            {
                this.docker.Move(new[] { dockable }, anchor);
            }

            anchor = null; // Disposal ownership is transferred
        }
        finally
        {
            anchor?.Dispose();
        }

        // Panels that share a dock have the size of the first one.
        var placed = dockable.Owner!;
        if (position != AnchorPosition.With)
        {
            this.docker.ResizeDock(
                placed,
                dockingInfo.Width.IsNullOrEmpty ? null : dockingInfo.Width,
                dockingInfo.Height.IsNullOrEmpty ? null : dockingInfo.Height);
        }

        if (dockingInfo.IsMinimized)
        {
            this.docker.MinimizeDock(placed);
        }
    }
}
