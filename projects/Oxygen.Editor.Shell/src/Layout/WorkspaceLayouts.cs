// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Docking;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// The layouts of a workspace window. Each kind of document has one, and the window has that of the active document: as it was left,
/// or as its preset has it. It is kept for the project from then on.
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
    private readonly IDocker docker;
    private readonly PanelRoutes panelRoutes;
    private readonly ContributionRegistry contributions;
    private readonly IDocumentArea area;
    private readonly DocumentEditors editors;
    private readonly KeptStates states;
    private readonly IOperationResultPublisher operationResults;
    private readonly IDisposable registration;

    private WorkspacePreset? preset;
    private KeptState<KeptLayout>? kept;
    private bool isChanging;
    private bool isKept;
    private bool isDisposed;

    /// <summary>Initializes a new instance of the <see cref="WorkspaceLayouts"/> class.</summary>
    /// <param name="context">Whose layouts they are, and the first ones.</param>
    /// <param name="docker">The window's docker.</param>
    /// <param name="panelRoutes">The routes of the window's panels.</param>
    /// <param name="contributions">The window's panels.</param>
    /// <param name="area">The window's documents, one of which is active.</param>
    /// <param name="editors">The editors of the kinds of documents, which name their layouts.</param>
    /// <param name="states">Keeps the layouts from one start to the next.</param>
    /// <param name="commands">The window's commands, one of which brings back the first layout.</param>
    /// <param name="operationResults">Tells the user when a layout cannot be kept.</param>
    public WorkspaceLayouts(
        WorkspaceLayoutContext context,
        IDocker docker,
        PanelRoutes panelRoutes,
        ContributionRegistry contributions,
        IDocumentArea area,
        DocumentEditors editors,
        KeptStates states,
        ICommandService commands,
        IOperationResultPublisher operationResults)
    {
        ArgumentNullException.ThrowIfNull(docker);
        ArgumentNullException.ThrowIfNull(area);
        ArgumentNullException.ThrowIfNull(commands);
        this.context = context;
        this.docker = docker;
        this.panelRoutes = panelRoutes;
        this.contributions = contributions;
        this.area = area;
        this.editors = editors;
        this.states = states;
        this.operationResults = operationResults;

        docker.LayoutChanged += this.OnLayoutChanged;
        area.ActiveDocumentChanged += this.OnActiveDocumentChanged;
        this.registration = commands.Register(this);
    }

    /// <summary>Gets the change to the layout of the active document that began last. It never fails.</summary>
    internal Task Following { get; private set; } = Task.CompletedTask;

    /// <summary>Opens a layout: its panels, where they were.</summary>
    /// <param name="name">The name of the layout.</param>
    /// <returns>A task that completes when the panels are in their places.</returns>
    public Task OpenAsync(string name) => this.ChangeAsync(() => this.ApplyAsync(this.PresetOf(name)));

    /// <summary>Shows a panel: where it was, or else where the preset has it.</summary>
    /// <param name="panel">The panel.</param>
    /// <returns>A task that completes when the panel shows.</returns>
    public Task ShowAsync(Dockable panel) => this.preset?.ShowAsync(this.docker, panel) ?? this.docker.ShowAsync(panel);

    /// <inheritdoc/>
    public bool CanExecute(string commandId)
        => string.Equals(commandId, ShellCommands.ResetLayout.Id, StringComparison.Ordinal) && this.preset is not null && !this.isChanging;

    /// <inheritdoc/>
    public Task ExecuteAsync(string commandId) => this.CanExecute(commandId) ? this.ChangeAsync(() => this.ResetAsync(this.preset!)) : Task.CompletedTask;

    /// <inheritdoc/>
    public void Dispose()
    {
        this.isDisposed = true;
        this.docker.LayoutChanged -= this.OnLayoutChanged;
        this.area.ActiveDocumentChanged -= this.OnActiveDocumentChanged;
        this.registration.Dispose();
    }

    /// <summary>Gets the identity of a layout in the editor database.</summary>
    /// <param name="name">The name of the layout.</param>
    /// <returns>The key.</returns>
    internal static SettingKey<KeptLayout> KeyOf(string name) => new("Shell", "Layout." + name);

    private WorkspacePreset PresetOf(string? name)
        => this.context.Presets.FirstOrDefault(preset => string.Equals(preset.Name, name, StringComparison.Ordinal)) ?? this.context.Presets[0];

    // Another document can become active during a change. The last one has its layout in the end.
    private async Task ChangeAsync(Func<Task> change)
    {
        this.isChanging = true;
        try
        {
            await change().ConfigureAwait(true);
            while (this.FindLayoutToFollow() is { } next)
            {
                await this.ApplyAsync(next).ConfigureAwait(true);
            }
        }
        finally
        {
            this.isChanging = false;
        }
    }

    // A window without a document keeps the layout that it has.
    private WorkspacePreset? FindLayoutToFollow()
        => !this.isDisposed && this.preset is not null && this.area.ActiveDocument is { } document
            && this.PresetOf(this.editors.Of(document.Kind).Layout) is var wanted && wanted != this.preset
                ? wanted
                : null;

    private void OnActiveDocumentChanged(object? sender, EventArgs args)
    {
        if (!this.isChanging && this.FindLayoutToFollow() is not null)
        {
            this.Following = this.FollowAsync();
        }
    }

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Nobody awaits it. People are told, and the panels stay as they are.")]
    private async Task FollowAsync()
    {
        try
        {
            await this.ChangeAsync(static () => Task.CompletedTask).ConfigureAwait(true);
        }
        catch (Exception) when (this.isDisposed)
        {
            // The window closed meanwhile.
        }
        catch (Exception exception)
        {
            this.OnNotKept(new KeptStateFailure(KeptStateProblem.Unreadable, exception));
        }
    }

    private async Task ApplyAsync(WorkspacePreset next)
    {
        if (this.isKept)
        {
            // A window that floats tells only when it rests that it was moved.
            this.Keep();
        }

        this.preset = next;
        this.kept = this.states.ForProject(
            KeyOf(next.Name),
            this.context.Settings,
            this.context.ProjectId,
            new KeptStateOptions<KeptLayout>
            {
                IsUsable = static stored => stored.Version == CurrentVersion && stored.Layout?.CanBeRestored() == true,
                Failed = this.OnNotKept,
            });
        var stored = (await this.kept.LoadAsync().ConfigureAwait(true))?.Layout;
        this.isKept = stored is not null;

        var layout = stored ?? next.CreateLayout();
        var panels = layout.GetOpenPanels().Where(id => this.contributions.FindPanel(id) is not null).Select(static id => $"//{id}:{id}");
        await this.panelRoutes.OpenAllAsync($"/({this.context.DocumentRoute}{string.Concat(panels)})?layout={next.Name}").ConfigureAwait(true);
        await this.RestoreAsync(layout).ConfigureAwait(true);

        // Nobody has used a panel of this layout yet.
        this.docker.Use(dock: null);
    }

    // Puts the preset in the place of what was kept.
    private async Task ResetAsync(WorkspacePreset first)
    {
        var layout = first.CreateLayout();
        foreach (var panel in layout.GetOpenPanels().Select(this.contributions.FindPanel).OfType<PanelDescriptor>())
        {
            _ = await this.panelRoutes.OpenAsync(panel.Id, panel.ViewModelType).ConfigureAwait(true);
        }

        await this.RestoreAsync(layout).ConfigureAwait(true);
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
        if (!this.isChanging)
        {
            this.Keep();
        }
    }

    private void Keep()
    {
        this.isKept = true;
        this.kept?.Keep(new KeptLayout(this.context.ProjectId, CurrentVersion, this.docker.DescribeLayout()));
    }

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
