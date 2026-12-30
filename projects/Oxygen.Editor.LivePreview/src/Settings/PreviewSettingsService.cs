// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Runtime.Diagnostics;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.LivePreview.Settings;

/// <summary>
///     Owns the session's project's embedded-engine preferences, the user's ground grid preferences and their
///     user-local persistence.
/// </summary>
/// <remarks>
///     The scene editor restores the preferences when it opens. The engine takes them only while it runs: the
///     service applies them then, and again whenever the engine starts running, so a start after a failed one shows
///     them too. A change while the engine is down is kept and saved, and reaches the engine when it starts. Once
///     the session's lifetime ends, a restoration still in flight no longer changes the shared engine.
///     <para>
///     Vsync and the frame rate are variables of the engine too. When a command has set one of them, the service takes
///     the new value and keeps it, so there is one setting with two places to change it.
///     </para>
/// </remarks>
/// <param name="engine">The shared embedded runtime.</param>
/// <param name="states">Keeps the records from one start to the next.</param>
/// <param name="session">The project session the preferences belong to.</param>
/// <param name="results">The visible diagnostic publisher.</param>
/// <param name="status">The workspace diagnostic status.</param>
/// <param name="loggerFactory">The optional logger factory.</param>
/// <param name="variables">The engine's variables, if somebody can set them with commands.</param>
public sealed partial class PreviewSettingsService(
    IEngineService engine,
    KeptStates states,
    IProjectSession session,
    IOperationResultPublisher results,
    IStatusReducer status,
    ILoggerFactory? loggerFactory = null,
    EngineCatalog? variables = null) : ObservableObject, IDisposable
{
    /// <summary>The project-scoped preference identity in the editor database.</summary>
    public static readonly SettingKey<Preferences> Key = new("WorldEditor", "Preview");

    /// <summary>The user's ground grid preference identity, shared by every project.</summary>
    internal static readonly SettingKey<GroundGridSettings> GroundGridKey = new("WorldEditor", "GroundGrid");

    private const string VSyncVariable = "gfx.vsync";
    private const string FrameRateVariable = "ngin.target_fps";

    private readonly ILogger logger = loggerFactory?.CreateLogger<PreviewSettingsService>() ?? NullLogger<PreviewSettingsService>.Instance;

    private GroundGridPreferences? groundGrid;
    private Task? restoration;
    private bool restored;
    private Preferences accepted = new();
    private int maxFrameRateCap = EngineConstants.DefaultFrameRateCap;
    private SynchronizationContext? owner;
    private bool watchingEngine;

    /// <summary>Gets or sets a value indicating whether presents wait for the display's vertical blank.</summary>
    public bool VSyncEnabled
    {
        get => this.accepted.VSyncEnabled;
        set => this.Apply(this.accepted with { VSyncEnabled = value }, nameof(this.VSyncEnabled));
    }

    /// <summary>Gets or sets a value indicating whether the engine frame rate is capped at <see cref="FrameRateCap"/>.</summary>
    public bool FrameRateCapEnabled
    {
        get => this.accepted.FrameRateCapEnabled;
        set => this.Apply(this.accepted with { FrameRateCapEnabled = value }, nameof(this.FrameRateCapEnabled));
    }

    /// <summary>Gets or sets the frame-rate cap, kept while the cap is off.</summary>
    public int FrameRateCap
    {
        get => this.accepted.FrameRateCap;
        set => this.Apply(this.accepted with { FrameRateCap = value }, nameof(this.FrameRateCap));
    }

    /// <summary>Gets the highest frame-rate cap the engine supports.</summary>
    public int MaxFrameRateCap
    {
        get => this.maxFrameRateCap;
        private set => this.SetProperty(ref this.maxFrameRateCap, value);
    }

    /// <summary>Gets or sets a value indicating whether every visible viewport pane renders each frame.</summary>
    public bool AlwaysRenderPanes
    {
        get => this.accepted.AlwaysRenderPanes;
        set => this.Apply(this.accepted with { AlwaysRenderPanes = value }, nameof(this.AlwaysRenderPanes));
    }

    /// <summary>Gets the user's ground grid preferences, applied to every viewport pane.</summary>
    public GroundGridPreferences GroundGrid => this.groundGrid ??= new(this);

    private ProjectContext Project => session.Context;

    private KeptState<Preferences> Kept => field ??= states.ForProject(
        Key,
        this.Project.SettingsScope,
        this.Project.ProjectId,
        new KeptStateOptions<Preferences>
        {
            IsUsable = stored => stored.FrameRateCap >= 1 && (!this.IsEngineRunning || stored.FrameRateCap <= engine.MaxTargetFps),
            Failed = this.OnPreferencesNotKept,
        });

    private KeptState<GroundGridSettings> KeptGroundGrid => field ??= states.ForUser(
        GroundGridKey,
        new KeptStateOptions<GroundGridSettings> { Failed = this.OnGroundGridNotKept });

    private bool IsEngineRunning => engine.State == EngineServiceState.Running;

    /// <summary>Tells whether a variable of the engine is one of these settings, in the engine that draws the viewports.</summary>
    /// <param name="variable">The variable's name.</param>
    /// <returns><see langword="true"/> for vsync and the frame rate.</returns>
    public static bool IsSetting(string variable) => variable is VSyncVariable or FrameRateVariable;

    /// <summary>Restores the project's preferences once; the scene editor calls it when it opens.</summary>
    /// <returns>The restoration task.</returns>
    public Task EnsureRestoredAsync()
    {
        if (this.restoration is { } started)
        {
            return started;
        }

        this.WatchEngine();
        return this.restoration = this.RestoreAsync();
    }

    /// <summary>Waits for accepted preference writes before closing the workspace.</summary>
    /// <returns>The pending persistence task.</returns>
    public Task FlushAsync() => Task.WhenAll(this.Kept.FlushAsync(), this.KeptGroundGrid.FlushAsync());

    /// <inheritdoc/>
    public void Dispose()
    {
        if (this.watchingEngine)
        {
            engine.StateChanged -= this.OnEngineStateChanged;
            variables?.VariableSet -= this.OnVariableSet;
            this.watchingEngine = false;
        }
    }

    /// <summary>Applies an edited ground grid to every pane and saves it for the user.</summary>
    /// <param name="requested">The edited grid; values outside the engine's ranges are clamped.</param>
    internal void ApplyGroundGrid(GroundGridSettings requested)
    {
        var next = GroundGridRanges.Clamp(requested, this.GroundGrid.Value);
        if (next == this.GroundGrid.Value && !this.KeptGroundGrid.LastWriteFailed)
        {
            if (next != requested)
            {
                this.GroundGrid.Refresh();
            }

            return;
        }

        try
        {
            if (this.IsEngineRunning)
            {
                engine.SetGroundGrid(next);
            }
        }
        catch (InvalidOperationException failure)
        {
            this.GroundGrid.Refresh();
            this.ReportFailure(
                "GROUND_GRID_REJECTED",
                "Ground grid setting was not applied",
                "The runtime rejected the ground grid setting.",
                failure);
            return;
        }

        this.GroundGrid.Accept(next);
        this.KeptGroundGrid.Keep(next);
    }

    private static string RejectionCode(string property) => property switch
    {
        nameof(VSyncEnabled) => "VSYNC_REJECTED",
        nameof(AlwaysRenderPanes) => "PANE_RENDERING_REJECTED",
        _ => "TARGET_FPS_REJECTED",
    };

    private async Task RestoreAsync()
    {
        var value = await this.Kept.LoadAsync().ConfigureAwait(true) ?? new Preferences { ProjectId = this.Project.ProjectId };
        var grid = await this.KeptGroundGrid.LoadAsync().ConfigureAwait(true) is { } stored ? GroundGridRanges.Restore(stored) : this.GroundGrid.Value;
        if (session.Lifetime.IsCancellationRequested)
        {
            return;
        }

        this.restored = true;
        this.SetAccepted(value);
        this.GroundGrid.Accept(grid);
        this.ApplyAllToEngine();
    }

    private void OnPreferencesNotKept(KeptStateFailure failure)
    {
        if (failure.Problem is KeptStateProblem.NotSaved)
        {
            this.ReportFailure(
                "SAVE_FAILED",
                "Preview preferences were not saved",
                "Applied for this session, but could not save. Change the setting again to retry.",
                failure.Exception);
        }
        else
        {
            this.ReportFailure(
                "LOAD_FAILED",
                "Preview preferences could not be restored",
                "Using vsync and no frame-rate cap. See Details for the storage error.",
                failure.Exception);
        }
    }

    private void OnGroundGridNotKept(KeptStateFailure failure)
    {
        if (failure.Problem is KeptStateProblem.NotSaved)
        {
            this.ReportFailure(
                "GROUND_GRID_SAVE_FAILED",
                "Ground grid preferences were not saved",
                "Applied for this session, but could not save. Change the setting again to retry.",
                failure.Exception);
        }
        else
        {
            this.ReportFailure(
                "GROUND_GRID_LOAD_FAILED",
                "Ground grid preferences could not be restored",
                "Using the default ground grid. See Details for the storage error.",
                failure.Exception);
        }
    }

    private void Apply(Preferences requested, string property)
    {
        try
        {
            if (!this.restored || session.Lifetime.IsCancellationRequested)
            {
                throw new InvalidOperationException("The project's preview preferences are not active.");
            }

            var next = requested with
            {
                ProjectId = this.Project.ProjectId,
                FrameRateCap = Math.Clamp(requested.FrameRateCap, 1, this.MaxFrameRateCap),
            };
            if (next == this.accepted && !this.Kept.LastWriteFailed)
            {
                return;
            }

            if (this.IsEngineRunning)
            {
                this.ApplyToEngine(this.accepted, next);
            }

            this.SetAccepted(next);
            this.Kept.Keep(next);
        }
        catch (Exception failure) when (failure is InvalidOperationException or ArgumentOutOfRangeException)
        {
            this.OnPropertyChanged(property);
            this.ReportFailure(
                RejectionCode(property),
                "Preview setting was not applied",
                "The runtime rejected the preview setting.",
                failure);
        }
    }

    /// <summary>Pushes the settings that differ from <paramref name="previous"/>, or all of them when none were applied.</summary>
    private void ApplyToEngine(Preferences? previous, Preferences next)
    {
        if (previous?.VSyncEnabled != next.VSyncEnabled)
        {
            engine.SetVSyncEnabled(next.VSyncEnabled);
        }

        if (previous is null || previous.FrameRateCapEnabled != next.FrameRateCapEnabled || previous.FrameRateCap != next.FrameRateCap)
        {
            engine.TargetFps = next.FrameRateCapEnabled ? (uint)next.FrameRateCap : 0U;
        }

        if (previous?.AlwaysRenderPanes != next.AlwaysRenderPanes)
        {
            engine.SetAlwaysRenderPanes(next.AlwaysRenderPanes);
        }

        // No command has set them, so nobody else tells that they have changed.
        _ = variables?.ReadAgainAsync(VSyncVariable, FrameRateVariable);
    }

    // The engine has the value already; this makes it the project's.
    private void OnVariableSet(object? sender, EngineVariableEventArgs args)
    {
        if (!this.restored || session.Lifetime.IsCancellationRequested)
        {
            return;
        }

        switch (args.Variable.Name)
        {
            case VSyncVariable when bool.TryParse(args.Variable.Value, out var isOn):
                this.VSyncEnabled = isOn;
                break;
            case FrameRateVariable when int.TryParse(args.Variable.Value, CultureInfo.InvariantCulture, out var rate):
                this.Apply(
                    rate == 0 ? this.accepted with { FrameRateCapEnabled = false } : this.accepted with { FrameRateCapEnabled = true, FrameRateCap = rate },
                    nameof(this.FrameRateCap));
                break;
            default:
                break;
        }
    }

    private void WatchEngine()
    {
        if (this.watchingEngine)
        {
            return;
        }

        this.owner = SynchronizationContext.Current;
        engine.StateChanged += this.OnEngineStateChanged;
        variables?.VariableSet += this.OnVariableSet;
        this.watchingEngine = true;
    }

    // An engine that starts running takes the accepted preferences again.
    private void OnEngineStateChanged(object? sender, EngineStateChangedEventArgs args)
    {
        if (args.State != EngineServiceState.Running)
        {
            return;
        }

        if (this.owner is { } context && SynchronizationContext.Current != context)
        {
            context.Post(_ => this.ApplyAllToEngine(), state: null);
            return;
        }

        this.ApplyAllToEngine();
    }

    // The preferences stay accepted when the engine rejects them; it is asked again when it next starts running.
    private void ApplyAllToEngine()
    {
        if (!this.restored || session.Lifetime.IsCancellationRequested || !this.IsEngineRunning)
        {
            return;
        }

        try
        {
            this.MaxFrameRateCap = (int)engine.MaxTargetFps;
            var applied = this.accepted with { FrameRateCap = Math.Clamp(this.accepted.FrameRateCap, 1, this.MaxFrameRateCap) };
            this.ApplyToEngine(previous: null, applied);
            this.SetAccepted(applied);
            engine.SetGroundGrid(this.GroundGrid.Value);
        }
        catch (InvalidOperationException failure)
        {
            this.ReportFailure("APPLY_FAILED", "Preview settings were not applied", "The runtime rejected the preview settings.", failure);
        }
    }

    private void SetAccepted(Preferences value)
    {
        var previous = this.accepted;
        this.accepted = value;
        if (previous.VSyncEnabled != value.VSyncEnabled)
        {
            this.OnPropertyChanged(nameof(this.VSyncEnabled));
        }

        if (previous.FrameRateCapEnabled != value.FrameRateCapEnabled)
        {
            this.OnPropertyChanged(nameof(this.FrameRateCapEnabled));
        }

        if (previous.FrameRateCap != value.FrameRateCap)
        {
            this.OnPropertyChanged(nameof(this.FrameRateCap));
        }

        if (previous.AlwaysRenderPanes != value.AlwaysRenderPanes)
        {
            this.OnPropertyChanged(nameof(this.AlwaysRenderPanes));
        }
    }

    private void ReportFailure(string code, string title, string message, Exception exception)
    {
        this.LogPreferenceFailure(exception, code);
        var project = this.Project;
        RuntimeOperationResults.PublishFailure(
            results,
            status,
            RuntimeOperationKinds.SettingsApply,
            FailureDomain.Settings,
            DiagnosticCodes.SettingsPrefix + code,
            title,
            message,
            new AffectedScope { ProjectId = project.ProjectId, ProjectName = project.Name, ProjectPath = project.ProjectRoot.FullPath },
            exception: exception);
    }

    /// <summary>The saved user preferences, guarded by project identity.</summary>
    /// <remarks>
    ///     Defaults apply to members a stored value lacks, so preferences saved before vsync, the frame-rate cap and
    ///     pane rendering existed restore with vsync on and no cap. Engine logging verbosity is an engine startup
    ///     setting, not a preview preference.
    /// </remarks>
    public sealed record Preferences : IProjectRecord
    {
        /// <summary>Gets the project owning these preferences.</summary>
        public Guid ProjectId { get; init; }

        /// <summary>Gets a value indicating whether presents wait for the display's vertical blank.</summary>
        public bool VSyncEnabled { get; init; } = true;

        /// <summary>Gets a value indicating whether the frame rate is capped.</summary>
        public bool FrameRateCapEnabled { get; init; }

        /// <summary>Gets the frame-rate cap, kept while the cap is off.</summary>
        public int FrameRateCap { get; init; } = EngineConstants.DefaultFrameRateCap;

        /// <summary>Gets a value indicating whether every visible viewport pane renders each frame.</summary>
        public bool AlwaysRenderPanes { get; init; }
    }
}
