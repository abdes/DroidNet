// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.Diagnostics.CodeAnalysis;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Hosting.WinUI;
using DroidNet.Routing;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;

namespace Oxygen.Editor.Cooking;

/// <summary>Projects scoped cook history without moving selection for background updates.</summary>
[RetainedViewModel]
public sealed partial class CookingPanelViewModel : ObservableObject, IDisposable
{
    /// <summary>The narrowest the list of cooks can be, in pixels.</summary>
    public const double MinRunListWidth = 150;

    /// <summary>The application-wide identity of the panel's state in the editor database.</summary>
    internal static readonly SettingKey<Preferences> Key = new("Cooking", "Panel");

    private readonly ICookRunService runs;
    private readonly IContentPipelineService pipeline;
    private readonly IProjectSession session;
    private readonly ICookRecovery recovery;
    private readonly HostingContext hosting;
    private readonly Dictionary<Guid, CookingRunViewModel> items = [];
    private readonly KeptState<Preferences> kept;
    private readonly Lock pendingLock = new();
    private readonly Dictionary<Guid, CookRunChangedEventArgs> pendingUpdates = [];
    private bool updateQueued;
    private bool isShowingKept;
    private bool reconciling;
    private bool disposed;

    /// <summary>Initializes a new instance of the <see cref="CookingPanelViewModel"/> class.</summary>
    /// <param name="runs">The coordinator's run history and controls.</param>
    /// <param name="pipeline">The shared cook entry points for every scope.</param>
    /// <param name="session">The project session the panel lives in.</param>
    /// <param name="recovery">Document/property recovery navigation.</param>
    /// <param name="hosting">The authoring dispatcher.</param>
    /// <param name="states">Keeps how the user left the panel from one start to the next.</param>
    public CookingPanelViewModel(
        ICookRunService runs,
        IContentPipelineService pipeline,
        IProjectSession session,
        ICookRecovery recovery,
        HostingContext hosting,
        KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(states);
        this.runs = runs;
        this.pipeline = pipeline;
        this.session = session;
        this.recovery = recovery;
        this.hosting = hosting;
        this.runs.RunChanged += this.OnRunChanged;
        foreach (var run in this.runs.Runs)
        {
            this.ApplyRun(new(run));
        }

        this.kept = states.ForUser(Key);
        this.Loading = this.LoadAsync();
    }

    /// <summary>Occurs only when explicit work requests panel activation.</summary>
    public event EventHandler? RevealRequested;

    /// <summary>Gets the active project's compact run list.</summary>
    public ObservableCollection<CookingRunViewModel> Runs { get; } = [];

    /// <summary>Gets visibility of the selected cook's details.</summary>
    public Microsoft.UI.Xaml.Visibility DetailsVisibility => this.SelectedRun is null ? Microsoft.UI.Xaml.Visibility.Collapsed : Microsoft.UI.Xaml.Visibility.Visible;

    /// <summary>Gets visibility of the empty-session message.</summary>
    public Microsoft.UI.Xaml.Visibility EmptyVisibility => this.SelectedRun is null ? Microsoft.UI.Xaml.Visibility.Visible : Microsoft.UI.Xaml.Visibility.Collapsed;

    [ObservableProperty]
    public partial CookingRunViewModel? SelectedRun { get; set; }

    [ObservableProperty]
    public partial bool ShowAll { get; set; }

    /// <summary>Gets or sets the width of the list of cooks while it is beside the details, in pixels.</summary>
    [ObservableProperty]
    public partial double RunListWidth { get; set; } = 220;

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(ActionErrorVisibility))]
    public partial string ActionError { get; set; } = string.Empty;

    /// <summary>Gets the load of the kept state. It never fails.</summary>
    internal Task Loading { get; }

    /// <summary>Gets visibility of an actionable recovery failure.</summary>
    public Microsoft.UI.Xaml.Visibility ActionErrorVisibility => string.IsNullOrEmpty(this.ActionError) ? Microsoft.UI.Xaml.Visibility.Collapsed : Microsoft.UI.Xaml.Visibility.Visible;

    /// <inheritdoc />
    public void Dispose()
    {
        lock (this.pendingLock)
        {
            this.disposed = true;
            this.pendingUpdates.Clear();
        }

        this.runs.RunChanged -= this.OnRunChanged;
        GC.SuppressFinalize(this);
    }

    partial void OnShowAllChanged(bool value)
    {
        this.ReconcileRuns();
        this.Keep();
    }

    partial void OnRunListWidthChanged(double value)
    {
        var allowed = double.IsFinite(value) ? Math.Max(value, MinRunListWidth) : MinRunListWidth;
        if (allowed != value)
        {
            this.RunListWidth = allowed;
            return;
        }

        this.Keep();
    }

    partial void OnSelectedRunChanged(CookingRunViewModel? value)
    {
        this.ActionError = string.Empty;
        this.OnPropertyChanged(nameof(this.DetailsVisibility));
        this.OnPropertyChanged(nameof(this.EmptyVisibility));
        this.ReconcileRuns();
    }

    private void Keep()
    {
        if (!this.isShowingKept)
        {
            this.kept.Keep(new Preferences(this.ShowAll, this.RunListWidth));
        }
    }

    private async Task LoadAsync()
    {
        if (await this.kept.LoadAsync().ConfigureAwait(true) is { } stored)
        {
            this.isShowingKept = true;
            this.ShowAll = stored.ShowAll;
            this.RunListWidth = stored.RunListWidth;
            this.isShowingKept = false;
        }
    }

    private void OnRunChanged(object? sender, CookRunChangedEventArgs args)
    {
        lock (this.pendingLock)
        {
            if (this.disposed)
            {
                return;
            }

            if (this.pendingUpdates.TryGetValue(args.Run.OperationId, out var previous))
            {
                args = new(args.Run.Revision >= previous.Run.Revision ? args.Run : previous.Run, args.Reveal || previous.Reveal);
            }

            this.pendingUpdates[args.Run.OperationId] = args;
            if (this.updateQueued)
            {
                return;
            }

            this.updateQueued = true;
        }

        // Snapshots retain every message and asset; only redundant UI projections are coalesced.
        // Defer until the initiating menu handler has returned before requesting panel activation.
        if (!this.hosting.Dispatcher.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, this.ApplyPendingUpdates))
        {
            lock (this.pendingLock)
            {
                this.pendingUpdates.Clear();
                this.updateQueued = false;
            }
        }
    }

    private void ApplyPendingUpdates()
    {
        CookRunChangedEventArgs[] updates;
        lock (this.pendingLock)
        {
            updates = [.. this.pendingUpdates.Values];
            this.pendingUpdates.Clear();
            this.updateQueued = false;
        }

        foreach (var update in updates)
        {
            this.ApplyRun(update);
        }
    }

    private void ApplyRun(CookRunChangedEventArgs args)
    {
        if (this.disposed || args.Run.ProjectId != this.session.Context.ProjectId)
        {
            return;
        }

        if (!this.items.TryGetValue(args.Run.OperationId, out var item))
        {
            this.items.Add(args.Run.OperationId, item = new(args.Run));
        }
        else
        {
            item.Apply(args.Run);
        }

        if (args.Reveal)
        {
            this.SelectedRun = item;
        }

        this.ReconcileRuns();
        if (args.Reveal)
        {
            this.RevealRequested?.Invoke(this, EventArgs.Empty);
        }
    }

    private void ReconcileRuns()
    {
        if (this.reconciling)
        {
            return;
        }

        this.reconciling = true;
        try
        {
            var desired = this.items.Values.Where(item => this.ShowAll || ReferenceEquals(item, this.SelectedRun)
                    || !item.Snapshot.Request.IsAutomatic || !item.Snapshot.IsCompleted
                    || item.Snapshot.State is CookRunState.Failed or CookRunState.SucceededWithWarnings)
                .OrderBy(static item => item.Snapshot.IsCompleted)
                .ThenByDescending(static item => item.Snapshot.StartedAt)
                .ToArray();
            foreach (var item in this.Runs.Where(item => !desired.Contains(item)).ToArray())
            {
                _ = this.Runs.Remove(item);
            }

            for (var index = 0; index < desired.Length; index++)
            {
                var existing = this.Runs.IndexOf(desired[index]);
                if (existing < 0)
                {
                    this.Runs.Insert(index, desired[index]);
                }
                else if (existing != index)
                {
                    this.Runs.Move(existing, index);
                }
            }

            this.SelectedRun ??= this.Runs.FirstOrDefault();
        }
        finally
        {
            this.reconciling = false;
        }
    }

    [RelayCommand]
    private Task RetryAsync()
        => this.SelectedRun is { RetryVisibility: Microsoft.UI.Xaml.Visibility.Visible } selected
            && selected.Snapshot.ProjectId == this.session.Context.ProjectId
            ? selected.Snapshot.Request.TargetKind == CookTargetKind.Pak ? this.RetryPakAsync(selected.Snapshot)
            : this.ExecuteCookAsync(selected.Snapshot.Request with { IsAutomatic = false }) : Task.CompletedTask;

    [RelayCommand]
    private void ShowPak()
    {
        if (this.SelectedRun is { ShowPakVisibility: Microsoft.UI.Xaml.Visibility.Visible } selected)
        {
            this.ActionError = this.recovery.ShowPak(selected.Snapshot) ? string.Empty : $"The pak is no longer at '{selected.Snapshot.Request.Pak?.OutputPath}'.";
        }
    }

    [RelayCommand]
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A failed report-opening action stays with the selected cook and does not change its outcome.")]
    private async Task InspectAsync()
    {
        if (this.SelectedRun is not { InspectVisibility: Microsoft.UI.Xaml.Visibility.Visible } selected
            || selected.Snapshot.ProjectId != this.session.Context.ProjectId)
        {
            return;
        }

        var run = selected.Snapshot;
        try
        {
            if (!await this.recovery.InspectAsync(run).ConfigureAwait(true) && this.SelectedRun?.Snapshot.OperationId == run.OperationId)
            {
                this.ActionError = "The inspection document could not be opened.";
            }
        }
        catch (Exception exception)
        {
            if (this.SelectedRun?.Snapshot.OperationId == run.OperationId)
            {
                this.ActionError = exception.Message;
            }
        }
    }

    [RelayCommand]
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Explicit browser navigation reports failures in the selected run without changing its cook outcome.")]
    private async Task ShowImportedAssetsAsync()
    {
        if (this.SelectedRun is not { ShowImportedAssetsVisibility: Microsoft.UI.Xaml.Visibility.Visible } selected
            || selected.Snapshot.ProjectId != this.session.Context.ProjectId)
        {
            return;
        }

        var run = selected.Snapshot;
        this.ActionError = string.Empty;
        try
        {
            if (!await this.recovery.ShowImportedAssetsAsync(run).ConfigureAwait(true) && this.SelectedRun?.Snapshot.OperationId == run.OperationId)
            {
                this.ActionError = "The imported assets are no longer available in this project.";
            }
        }
        catch (Exception exception)
        {
            if (this.SelectedRun?.Snapshot.OperationId == run.OperationId)
            {
                this.ActionError = exception.Message;
            }
        }
    }

    [RelayCommand]
    private async Task CancelAsync()
    {
        if (this.SelectedRun is { CanCancel: true } selected)
        {
            await this.runs.CancelAsync(selected.Snapshot.OperationId).ConfigureAwait(true);
        }
    }

    [RelayCommand]
    private async Task GoToPropertyAsync(CookingIssueViewModel? issue)
    {
        if (issue is not null && this.SelectedRun is { } selected
            && !await this.recovery.GoToPropertyAsync(selected.Snapshot, issue.Diagnostic).ConfigureAwait(true))
        {
            this.ActionError = "The affected property is no longer available.";
        }
    }

    // A build the mount table refuses starts no run, so its refusal shows with the run that was retried.
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "The UI command boundary displays recovery failures while the coordinator retains the original pak outcome.")]
    private async Task RetryPakAsync(CookRunSnapshot run)
    {
        this.ActionError = string.Empty;
        try
        {
            if (await this.recovery.RetryPakAsync(run).ConfigureAwait(true) is { IsPublished: false } result
                && !this.runs.Runs.Any(existing => existing.OperationId == result.OperationId)
                && result.Diagnostics is [var refusal, ..])
            {
                this.ActionError = refusal.Message;
            }
        }
        catch (OperationCanceledException)
        {
            // The pak run already records cancellation after PakTool stops.
        }
        catch (Exception ex)
        {
            this.ActionError = ex.Message;
        }
    }

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "The UI command boundary displays recovery failures while the coordinator retains the original cook outcome.")]
    private async Task ExecuteCookAsync(CookRunRequest request)
    {
        this.ActionError = string.Empty;
        try
        {
            if (request.Import is { } import)
            {
                _ = await this.pipeline.ImportSourceAsync(import, CancellationToken.None).ConfigureAwait(true);
                return;
            }

            if (request.IsReimport)
            {
                _ = await this.pipeline.ReimportSourceAsync(request.ScopeUri!, this.session.Context, CancellationToken.None).ConfigureAwait(true);
                return;
            }

            if (!await this.recovery.SaveInputsAsync(request).ConfigureAwait(true))
            {
                return;
            }

            _ = request.TargetKind switch
            {
                CookTargetKind.CurrentScene => await this.pipeline.CookCurrentSceneAsync(request.ScopeUri!, CancellationToken.None).ConfigureAwait(true),
                CookTargetKind.Project => await this.pipeline.CookProjectAsync(CancellationToken.None).ConfigureAwait(true),
                CookTargetKind.Folder => await this.pipeline.CookFolderAsync(request.ScopeUri!, CancellationToken.None).ConfigureAwait(true),
                CookTargetKind.Changes => await this.pipeline.CookAssetsAsync(request.Assets, CancellationToken.None).ConfigureAwait(true),
                _ => await this.pipeline.CookAssetAsync(request.ScopeUri!, CancellationToken.None).ConfigureAwait(true),
            };
        }
        catch (OperationCanceledException)
        {
            // The scoped run already records cancellation after owned work stops.
        }
        catch (Exception ex)
        {
            this.ActionError = ex.Message;
        }
    }

    /// <summary>The stored state of the panel.</summary>
    /// <param name="ShowAll">Whether every cook is listed.</param>
    /// <param name="RunListWidth">The width of the list.</param>
    internal sealed record Preferences(bool ShowAll, double RunListWidth);
}
