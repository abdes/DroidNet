// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Composition;
using DroidNet.Routing;
using DryIoc;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.LivePreview.Session;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Routing;
using Oxygen.Editor.Scenes.Documents;
using Oxygen.Editor.Scripting;
using Oxygen.Editor.Sessions;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Editor.Shell.Layout;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Assets.Catalog;

namespace Oxygen.Editor.Workspace;

/// <summary>
///     The ViewModel of the world editor docking workspace.
/// </summary>
/// <remarks>
///     The workspace window has its own scope, created under the open project session's scope, and its own local router. Routes and
///     resolutions are isolated from the rest of the application: the view model resolves only through the window's
///     scope, and navigations, even the absolute ones, are relative to the workspace.
/// </remarks>
public partial class WorkspaceViewModel : DockingWorkspaceViewModel
{
    private readonly IReadOnlyList<IFeatureModule> modules;
    private readonly IReadOnlyList<IDocumentViewModule> documentViews;

    // The window's own routes, and one per contributed panel.
    private readonly Routes routes;
    private readonly ISessionWindows sessions;
    private readonly ILogger logger;
    private IProjectSession? session;
    private IDocumentArea? documentArea;
    private OpenDocumentsState? openDocuments;
    private IPlacementService? placement;
    private IAssetCatalog? assetCatalog;
    private PreviewSession? previewSession;
    private Task? startup;

    /// <summary>
    ///     Initializes a new instance of the <see cref="WorkspaceViewModel"/> class.
    /// </summary>
    /// <param name="sessions">The project session's windows, which creates the workspace window's scope and owns it.</param>
    /// <param name="router">The router for navigation within the workspace.</param>
    /// <param name="modules">The features whose panels and services each workspace window has.</param>
    /// <param name="documentViews">The views of the features' document editors, which each workspace window has.</param>
    /// <param name="loggerFactory">Optional logger factory for logging.</param>
    public WorkspaceViewModel(
        ISessionWindows sessions,
        IRouter router,
        IEnumerable<IFeatureModule> modules,
        IEnumerable<IDocumentViewModule> documentViews,
        ILoggerFactory? loggerFactory = null)
        : base(router, loggerFactory)
    {
        ArgumentNullException.ThrowIfNull(modules);
        ArgumentNullException.ThrowIfNull(documentViews);
        this.modules = [.. modules];
        this.documentViews = [.. documentViews];
        this.sessions = sessions;
        this.routes = CreateRoutes(this.modules);
        this.logger = loggerFactory?.CreateLogger<WorkspaceViewModel>() ?? NullLogger<WorkspaceViewModel>.Instance;
    }

    /// <inheritdoc />
    protected override object ThisViewModel => this;

    /// <inheritdoc />
    protected override string CenterOutletName => WorkspaceLayoutModule.DocumentOutlet;

    /// <inheritdoc />
    public override async Task OnNavigatedToAsync(IActiveRoute route, INavigationContext navigationContext)
    {
        await base.OnNavigatedToAsync(route, navigationContext).ConfigureAwait(true);
        this.OnScriptingNavigated();

        // Activation does not wait for the engine: the window replaces the Project Explorer's as soon as its panels
        // are in place, and the preview and the documents follow.
        this.startup ??= this.StartPreviewAsync();
    }

    /// <inheritdoc />
    protected override ScopeHandle CreateWindowScope(WindowId window, IReadOnlyList<IScopeModule<IWindowLayer>> modules)
        => this.sessions.OpenWindow(window, modules);

    /// <inheritdoc />
    protected override IReadOnlyList<IScopeModule<IWindowLayer>> CreateWindowModules(LocalRouterContext context)
        => EditorWindowModules.Workspace(this.routes, context, this.modules, this.documentViews);

    /// <inheritdoc />
    protected override void OnWindowScopeOpened(IResolver window)
    {
        ArgumentNullException.ThrowIfNull(window);

        this.session = window.Resolve<IProjectSession>();
        this.assetCatalog = window.Resolve<IAssetCatalog>();
        this.documentArea = window.Resolve<IDocumentArea>();
        this.openDocuments = window.Resolve<OpenDocumentsState>();
        this.placement = window.Resolve<IPlacementService>();
        this.previewSession = window.Resolve<PreviewSession>();
        this.ObservePreviewSession();
        this.playSession = window.Resolve<PlaySession>();
        this.scriptTooling = window.Resolve<ProjectScriptTooling>();
    }

    /// <inheritdoc />
    protected override Task OpenLayoutAsync(WorkspaceLayouts layouts)
    {
        ArgumentNullException.ThrowIfNull(layouts);
        return layouts.OpenAsync(FirstLayouts.Scene.Name);
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            this.UnobservePreviewSession();

            this.ShutdownPlayServices();

            _ = this.previewSession?.DisposeAsync();
            this.previewSession = null;

            this.documentArea = null;
            this.openDocuments = null;
            this.placement = null;
            this.assetCatalog = null;
            this.session = null;
        }

        base.Dispose(disposing);
    }

    // The window's own routes, and one per contributed panel, shown in the outlet of the panel's identity.
    private static Routes CreateRoutes(IEnumerable<IFeatureModule> modules)
        => new(
        [
            new Route
            {
                Path = string.Empty,
                Children = new Routes(
                [
                    new Route { Outlet = WorkspaceLayoutModule.DocumentOutlet, Path = WorkspaceLayoutModule.DocumentPath, ViewModelType = typeof(DocumentAreaViewModel) },
                    .. modules.SelectMany(static module => module.Panels).Select(static panel => new Route
                    {
                        Outlet = panel.Id, Path = panel.Id, MatchMethod = PathMatch.Full, ViewModelType = panel.ViewModelType,
                    }),
                ]),
            },
        ]);

    // The preview starts the engine and mounts the project's content; the documents open even when it fails, so
    // authoring still works and the workspace shows why the preview is unavailable.
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Nothing awaits the startup after activation; every failure is logged.")]
    private async Task StartPreviewAsync()
    {
        try
        {
            if (this.previewSession is { } preview)
            {
                _ = await preview.StartAsync().ConfigureAwait(true);
            }

            await this.OpenDocumentsAsync().ConfigureAwait(true);
        }
        catch (Exception failure)
        {
            this.LogStartupFailed(failure, this.session?.Context.Name);
        }
    }

    // The documents that were open come back. The default scene opens when there is none, and a scene that the activation
    // asks for always.
    private async Task OpenDocumentsAsync()
    {
        if (this.session?.Context is not { OpenInitialScene: true } project
            || this.assetCatalog is not { } catalog
            || this.documentArea is not { } area
            || this.openDocuments is not { } open)
        {
            return;
        }

        if ((await open.OpenAsync(area).ConfigureAwait(true) && project.InitialScene is null)
            || await SceneFiles.FindInitialAsync(catalog, project).ConfigureAwait(true) is not { } scene)
        {
            return;
        }

        if (!(await area.OpenAsync(scene).ConfigureAwait(true)).Succeeded)
        {
            this.LogInitialSceneNotOpened(scene, project.Name);
        }
    }
}
