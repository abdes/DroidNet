// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.Collections.Specialized;
using CommunityToolkit.Mvvm.ComponentModel;
using Microsoft.Extensions.Logging;
using Oxygen.Editor.LivePreview.Settings;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.LivePreview.Consoles;

/// <summary>
/// The consoles of the project session's two engines, the one that draws the viewports and that of the running game, and
/// which of them a line goes to.
/// </summary>
/// <remarks>It is used on the UI thread, and raises its events there.</remarks>
public sealed partial class EngineConsoles : ObservableObject, IEngineLineLog, IDisposable
{
    /// <summary>The source under which the engine that draws the viewports writes its log.</summary>
    public const string EditorLogSource = EngineConstants.LogCategory;

    private readonly IEngineCommands gameCommands;
    private readonly EngineConsole game;
    private readonly ObservableCollection<RunningEngineLine> running = [];
    private int holds;
    private EngineTarget? next;

    /// <summary>Initializes a new instance of the <see cref="EngineConsoles"/> class.</summary>
    /// <param name="editorCommands">The commands of the engine that draws the viewports.</param>
    /// <param name="gameCommands">The commands of the running game.</param>
    /// <param name="time">The clock.</param>
    /// <param name="loggerFactory">The logger factory, if any.</param>
    public EngineConsoles(IEngineCommands editorCommands, IEngineCommands gameCommands, TimeProvider time, ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(gameCommands);
        this.gameCommands = gameCommands;
        this.Editor = this.Follow(new EngineConsole(editorCommands, time, loggerFactory), EngineTarget.Editor);
        this.game = this.Follow(new EngineConsole(gameCommands, time, loggerFactory), EngineTarget.Game);
        this.Running = new(this.running);
        this.Target = this.HasGame ? EngineTarget.Game : EngineTarget.Editor;
        gameCommands.AvailabilityChanged += this.OnGameChanged;
    }

    /// <summary>Occurs when more is known of an engine, or when one is there or gone.</summary>
    public event EventHandler? KnowledgeChanged;

    /// <inheritdoc />
    public event EventHandler<EngineLineLogEventArgs>? LineLogged;

    /// <summary>Gets or sets the engine that lines go to. It turns to a game that starts, and back when the game ends.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Current))]
    public partial EngineTarget Target { get; set; }

    /// <summary>Gets the console of the engine that draws the viewports.</summary>
    public EngineConsole Editor { get; }

    /// <summary>Gets the console of the target.</summary>
    public EngineConsole Current => this.ConsoleOf(this.Target);

    /// <summary>Gets a value indicating whether a game runs, and there are two engines to choose from.</summary>
    public bool HasGame => this.gameCommands.IsAvailable;

    /// <summary>Gets the lines that have run for a while in either engine and have no answer yet.</summary>
    public ReadOnlyObservableCollection<RunningEngineLine> Running { get; }

    /// <summary>Gets the variables of an engine that somebody has changed. Those that are settings of the viewports never count.</summary>
    /// <param name="target">The engine.</param>
    /// <returns>The variables, by name.</returns>
    public IReadOnlyList<EngineVariable> ChangedIn(EngineTarget target)
        =>
        [
            .. this.ConsoleOf(target).Catalog.Variables.Values
                .Where(variable => IsChanged(variable, target))
                .OrderBy(static variable => variable.Name, StringComparer.Ordinal),
        ];

    /// <summary>Keeps the target while somebody types a line for it: a game that starts or ends does not turn it.</summary>
    /// <returns>What lets the target go again when it is disposed.</returns>
    public IDisposable HoldTarget()
    {
        this.holds++;
        return new Hold(this);
    }

    /// <inheritdoc />
    public void Dispose()
    {
        this.gameCommands.AvailabilityChanged -= this.OnGameChanged;
        this.Editor.Dispose();
        this.game.Dispose();
    }

    // A game that Play has started has no viewports: there, vsync is a variable like any other.
    private static bool IsChanged(EngineVariable variable, EngineTarget target)
        => variable.IsChanged && !(target == EngineTarget.Editor && PreviewSettingsService.IsSetting(variable.Name));

    private static LogLevel LevelOf(EngineReplyKind kind) => kind switch
    {
        EngineReplyKind.Failed => LogLevel.Error,
        EngineReplyKind.CalledOff => LogLevel.Warning,
        _ => LogLevel.Information,
    };

    private EngineConsole ConsoleOf(EngineTarget target) => target == EngineTarget.Game ? this.game : this.Editor;

    // The consoles live as long as this, so nothing has to be let go.
    private EngineConsole Follow(EngineConsole console, EngineTarget target)
    {
        console.Catalog.Changed += (_, _) => this.KnowledgeChanged?.Invoke(this, EventArgs.Empty);
        console.LineSent += (_, args) => this.LineLogged?.Invoke(this, new(target, LogLevel.Information, args.Line, isTyped: true));
        console.LineEnded += (_, args) =>
        {
            foreach (var reply in args.Replies)
            {
                this.LineLogged?.Invoke(this, new(target, LevelOf(reply.Kind), reply.Text, isTyped: false) { Data = reply.Data });
            }
        };
        ((INotifyCollectionChanged)console.Running).CollectionChanged += (_, args) =>
        {
            foreach (var ended in args.OldItems?.Cast<RunningLine>() ?? [])
            {
                _ = this.running.Remove(new RunningEngineLine(ended, target));
            }

            foreach (var begun in args.NewItems?.Cast<RunningLine>() ?? [])
            {
                this.running.Add(new RunningEngineLine(begun, target));
            }
        };
        return console;
    }

    private void OnGameChanged(object? sender, EventArgs args)
    {
        var target = this.HasGame ? EngineTarget.Game : EngineTarget.Editor;
        if (this.holds > 0)
        {
            this.next = target;
        }
        else
        {
            this.Target = target;
        }

        this.OnPropertyChanged(nameof(this.HasGame));
    }

    private void Release()
    {
        this.holds--;
        if (this.holds == 0 && this.next is { } target)
        {
            this.next = null;
            this.Target = target;
        }
    }

    private sealed class Hold(EngineConsoles consoles) : IDisposable
    {
        private bool released;

        public void Dispose()
        {
            if (!this.released)
            {
                this.released = true;
                consoles.Release();
            }
        }
    }
}
