// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using DroidNet.Routing;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// The layouts of a workspace window. It opens one by its name, as it was left or as its preset has it, and keeps it for the project
/// from then on.
/// </summary>
/// <remarks>
/// The panels come through their routes, so the URL of the window has the open ones and the name of the layout. Where they stand is
/// not in it: the docker knows that, and restores it when the routes are active.
/// </remarks>
public sealed class WorkspaceLayouts : ICommandHandler, IDisposable
{
    /// <summary>The code of the diagnostic for a layout that cannot be used, so that the first one is shown.</summary>
    public const string NotRestored = DiagnosticCodes.WorkspacePrefix + "LAYOUT_NOT_RESTORED";

    /// <summary>The code of the diagnostic for a layout that cannot be written.</summary>
    public const string NotSaved = DiagnosticCodes.WorkspacePrefix + "LAYOUT_NOT_SAVED";

    /// <summary>The payload version this editor reads and writes.</summary>
    internal const int CurrentVersion = 1;

    private readonly WorkspaceLayoutContext context;
    private readonly IRouter router;
    private readonly IDocker docker;
    private readonly PanelRoutes panelRoutes;
    private readonly ContributionRegistry contributions;
    private readonly KeptStates states;
    private readonly IOperationResultPublisher operationResults;
    private readonly IDisposable registration;

    private WorkspacePreset? preset;
    private KeptState<KeptLayout>? kept;
    private bool isRestoring;

    /// <summary>Initializes a new instance of the <see cref="WorkspaceLayouts"/> class.</summary>
    /// <param name="context">Whose layouts they are, and the first ones.</param>
    /// <param name="router">The window's router.</param>
    /// <param name="docker">The window's docker.</param>
    /// <param name="panelRoutes">The routes of the window's panels.</param>
    /// <param name="contributions">The window's panels.</param>
    /// <param name="states">Keeps the layouts from one start to the next.</param>
    /// <param name="commands">The window's commands, one of which brings back the first layout.</param>
    /// <param name="operationResults">Tells the user when a layout cannot be kept.</param>
    public WorkspaceLayouts(
        WorkspaceLayoutContext context,
        IRouter router,
        IDocker docker,
        PanelRoutes panelRoutes,
        ContributionRegistry contributions,
        KeptStates states,
        ICommandService commands,
        IOperationResultPublisher operationResults)
    {
        ArgumentNullException.ThrowIfNull(docker);
        ArgumentNullException.ThrowIfNull(commands);
        this.context = context;
        this.router = router;
        this.docker = docker;
        this.panelRoutes = panelRoutes;
        this.contributions = contributions;
        this.states = states;
        this.operationResults = operationResults;

        docker.LayoutChanged += this.OnLayoutChanged;
        this.registration = commands.Register(this);
    }

    /// <summary>Opens a layout: its panels, where they were.</summary>
    /// <param name="name">The name of the layout, which has a preset.</param>
    /// <returns>A task that completes when the panels are in their places.</returns>
    public async Task OpenAsync(string name)
    {
        this.preset = this.context.Presets.Single(preset => string.Equals(preset.Name, name, StringComparison.Ordinal));
        this.kept = this.states.ForProject(
            KeyOf(name),
            this.context.Settings,
            this.context.ProjectId,
            new KeptStateOptions<KeptLayout>
            {
                IsUsable = static stored => stored.Version == CurrentVersion && stored.Layout?.CanBeRestored() == true,
                Failed = this.OnNotKept,
            });

        this.isRestoring = true;
        try
        {
            var layout = (await this.kept.LoadAsync().ConfigureAwait(true))?.Layout ?? this.preset.CreateLayout();
            var panels = layout.GetOpenPanels().Where(id => this.contributions.FindPanel(id) is not null).Select(static id => $"//{id}:{id}");
            await this.router.NavigateAsync($"/({this.context.DocumentRoute}{string.Concat(panels)})?layout={name}").ConfigureAwait(true);
            await this.RestoreAsync(layout).ConfigureAwait(true);

            // Nobody has used a panel yet.
            this.docker.Use(dock: null);
        }
        finally
        {
            this.isRestoring = false;
        }
    }

    /// <summary>Shows a panel: where it was, or else where the preset has it.</summary>
    /// <param name="panel">The panel.</param>
    /// <returns>A task that completes when the panel shows.</returns>
    public Task ShowAsync(Dockable panel) => this.preset?.ShowAsync(this.docker, panel) ?? this.docker.ShowAsync(panel);

    /// <inheritdoc/>
    public bool CanExecute(string commandId)
        => string.Equals(commandId, ShellCommands.ResetLayout.Id, StringComparison.Ordinal) && this.preset is not null && !this.isRestoring;

    /// <inheritdoc/>
    public Task ExecuteAsync(string commandId) => this.CanExecute(commandId) ? this.ResetAsync(this.preset!) : Task.CompletedTask;

    /// <inheritdoc/>
    public void Dispose()
    {
        this.docker.LayoutChanged -= this.OnLayoutChanged;
        this.registration.Dispose();
    }

    /// <summary>Gets the identity of a layout in the editor database.</summary>
    /// <param name="name">The name of the layout.</param>
    /// <returns>The key.</returns>
    internal static SettingKey<KeptLayout> KeyOf(string name) => new("Shell", "Layout." + name);

    // Puts the preset in the place of what was kept.
    private async Task ResetAsync(WorkspacePreset first)
    {
        this.isRestoring = true;
        try
        {
            var layout = first.CreateLayout();
            foreach (var panel in layout.GetOpenPanels().Select(this.contributions.FindPanel).OfType<PanelDescriptor>())
            {
                _ = await this.panelRoutes.OpenAsync(panel.Id, panel.ViewModelType).ConfigureAwait(true);
            }

            await this.RestoreAsync(layout).ConfigureAwait(true);
        }
        finally
        {
            this.isRestoring = false;
        }

        this.Keep();
    }

    // The routes have made the panels. One without a route loses its place.
    private async Task RestoreAsync(DockingLayout layout)
    {
        await this.docker.RestoreLayoutAsync(layout, static _ => null).ConfigureAwait(true);
        this.docker.DumpWorkspace();
    }

    // What changes while a layout is restored is not what somebody arranged.
    private void OnLayoutChanged(object? sender, LayoutChangedEventArgs args)
    {
        if (!this.isRestoring)
        {
            this.Keep();
        }
    }

    private void Keep() => this.kept?.Keep(new KeptLayout(this.context.ProjectId, CurrentVersion, this.docker.DescribeLayout()));

    private void OnNotKept(KeptStateFailure failure)
    {
        var (code, title, message) = failure.Problem is KeptStateProblem.NotSaved
            ? (NotSaved, "The layout was not saved", "The panels stay where they are now. The next start shows them as they were saved last.")
            : (NotRestored, "The layout was not restored", "The saved layout cannot be used. The panels are where they stand at first.");
        WorkspaceFailures.Publish(this.operationResults, WorkspaceOperationKinds.KeepLayout, DiagnosticSeverity.Warning, code, title, message, failure.Exception);
    }

    /// <summary>A layout as it is kept.</summary>
    /// <param name="ProjectId">The project it belongs to.</param>
    /// <param name="Version">The payload version.</param>
    /// <param name="Layout">The arrangement of the panels.</param>
    internal sealed record KeptLayout(Guid ProjectId, int Version, DockingLayout? Layout) : IProjectRecord;
}
