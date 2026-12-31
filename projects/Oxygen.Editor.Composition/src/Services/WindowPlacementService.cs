// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using DroidNet.Aura.Windowing;
using DroidNet.Hosting.WinUI;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Services;

/// <summary>
///     Opens a window where the last one of its kind was closed: a workspace window where that of its project was, and the Start
///     window where the user left it. The kind of a window says for whom its position is kept.
/// </summary>
/// <remarks>
///     Aura tells of a window before it shows, so nobody sees it in another place first. The position is kept when the window
///     closes.
/// </remarks>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "injected into public Application class")]
public sealed partial class WindowPlacementService : IWindowCloseParticipant, IDisposable
{
    private readonly ILogger logger;
    private readonly IWindowManagerService windows;
    private readonly IReadOnlyList<WindowKind> kinds;
    private readonly IProjectSessionHost sessions;
    private readonly KeptStates states;
    private readonly HostingContext hosting;
    private readonly IDisposable windowEvents;
    private readonly Dictionary<WindowId, Position> positions = [];

    /// <summary>Initializes a new instance of the <see cref="WindowPlacementService"/> class.</summary>
    /// <param name="windows">The window manager, which tells of new windows and puts them in their places.</param>
    /// <param name="kinds">The kinds of windows.</param>
    /// <param name="sessions">The open project, whose workspace window opens after it.</param>
    /// <param name="states">Keeps the positions from one start to the next.</param>
    /// <param name="hosting">The UI thread, where a closing window is asked for its position.</param>
    /// <param name="loggerFactory">An optional logger factory for logging.</param>
    public WindowPlacementService(
        IWindowManagerService windows,
        IEnumerable<WindowKind> kinds,
        IProjectSessionHost sessions,
        KeptStates states,
        HostingContext hosting,
        ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(windows);
        this.logger = loggerFactory?.CreateLogger<WindowPlacementService>() ?? NullLogger<WindowPlacementService>.Instance;
        this.windows = windows;
        this.kinds = [.. kinds];
        this.sessions = sessions;
        this.states = states;
        this.hosting = hosting;

        windows.WindowClosed += this.OnWindowClosedAsync;
        this.windowEvents = windows.WindowEvents
            .Where(static change => change.EventType == WindowLifecycleEventType.Created)
            .Subscribe(change => this.OnWindowCreated(change.Context));
    }

    /// <inheritdoc/>
    public WindowCloseLevel Level => WindowCloseLevel.Window;

    /// <inheritdoc/>
    public Task<WindowCloseStep?> PrepareAsync(WindowClose close)
    {
        ArgumentNullException.ThrowIfNull(close);

        // A close ends on whichever thread it reached.
        return Task.FromResult<WindowCloseStep?>(this.positions.TryGetValue(close.Window, out var position)
            ? new WindowCloseStep(finalize: () => this.hosting.Dispatcher.DispatchAsync(() => this.KeepAsync(close.Window, position)))
            : WindowCloseStep.None);
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.windows.WindowClosed -= this.OnWindowClosedAsync;
        this.windowEvents.Dispose();
    }

    private static SettingKey<KeptPosition> KeyOf(WindowKind kind) => new("Shell", "Window." + kind.Name);

    private async void OnWindowCreated(IManagedWindow window)
    {
        if (this.FindPosition(window) is not { } position)
        {
            return;
        }

        this.positions[window.Id] = position;
        if (await position.State.LoadAsync().ConfigureAwait(true) is { } kept)
        {
            await this.windows.RestoreWindowPlacementAsync(window.Id, kept.Placement).ConfigureAwait(true);
            this.LogRestored(window.Id, position.Kind);
        }
    }

    // A window of a project that is open already belongs to it, and nothing is kept for a window that opens without one.
    private Position? FindPosition(IManagedWindow window)
    {
        if (this.kinds.FirstOrDefault(candidate => candidate.Category == window.Category) is not { } kind)
        {
            return null;
        }

        return kind.Position switch
        {
            WindowPositionOwner.User => new Position(kind, this.states.ForUser(KeyOf(kind)), ProjectId: Guid.Empty),
            WindowPositionOwner.Project when this.sessions.Current?.Context is { } project
                => new Position(kind, this.states.ForProject(KeyOf(kind), project.SettingsScope, project.ProjectId), project.ProjectId),
            _ => null,
        };
    }

    private Task KeepAsync(WindowId window, Position position)
    {
        if (this.windows.GetWindowPlacementString(window) is not { } placement)
        {
            return Task.CompletedTask;
        }

        position.State.Keep(new KeptPosition(position.ProjectId, placement));
        this.LogKept(window, position.Kind);
        return position.State.FlushAsync();
    }

    private Task OnWindowClosedAsync(object? sender, WindowClosedEventArgs args)
    {
        _ = this.positions.Remove(args.WindowId);
        return Task.CompletedTask;
    }

    /// <summary>The position of a window, as it is kept.</summary>
    /// <param name="ProjectId">The project it is kept for, or <see cref="Guid.Empty"/> when it is kept for the user.</param>
    /// <param name="Placement">The position, as Aura describes it.</param>
    private sealed record KeptPosition(Guid ProjectId, string Placement) : IProjectRecord;

    private sealed record Position(WindowKind Kind, KeptState<KeptPosition> State, Guid ProjectId);
}
