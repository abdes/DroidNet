// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.Text.Json;
using System.Text.Json.Nodes;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>The console of one engine: it runs lines and sets variables there, and knows its commands and variables, and what still runs.</summary>
/// <remarks>
/// The engine reads the line. The console sends it as it was typed, and changes no word of the answer. It is used on the
/// UI thread, and raises its events there.
/// </remarks>
public sealed class EngineConsole : IDisposable
{
    /// <summary>How long a line runs before it is among the <see cref="Running"/> ones, so that a ring does not blink at every line.</summary>
    public static readonly TimeSpan RunningAfter = TimeSpan.FromMilliseconds(500);

    private const string RunLine = "cmd.run";
    private const string SetVariable = "cvar.set";

    private static readonly JsonSerializerOptions IndentedJson = new() { WriteIndented = true };

    private readonly IEngineCommands engine;
    private readonly TimeProvider time;
    private readonly ObservableCollection<RunningLine> running = [];

    /// <summary>Initializes a new instance of the <see cref="EngineConsole"/> class.</summary>
    /// <param name="engine">The commands of the engine.</param>
    /// <param name="time">The clock.</param>
    /// <param name="loggerFactory">The logger factory, if any.</param>
    public EngineConsole(IEngineCommands engine, TimeProvider time, ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(engine);
        ArgumentNullException.ThrowIfNull(time);
        this.engine = engine;
        this.time = time;
        this.Running = new(this.running);
        this.Catalog = new(engine, loggerFactory?.CreateLogger<EngineConsole>() ?? NullLogger<EngineConsole>.Instance);
    }

    /// <summary>Occurs when a line goes to the engine.</summary>
    public event EventHandler<EngineLineEventArgs>? LineSent;

    /// <summary>Occurs when a line has ended, with what the engine has said.</summary>
    public event EventHandler<EngineReplyEventArgs>? LineEnded;

    /// <summary>Gets a value indicating whether the engine takes lines now.</summary>
    public bool IsAvailable => this.engine.IsAvailable;

    /// <summary>Gets what is known of the engine's commands and variables.</summary>
    public EngineCatalog Catalog { get; }

    /// <summary>Gets the lines that have run for a while and have no answer yet.</summary>
    public ReadOnlyObservableCollection<RunningLine> Running { get; }

    /// <summary>Runs a line. It never fails: when there is no engine, this is the answer.</summary>
    /// <param name="line">The line, as it was typed.</param>
    /// <returns>A task that completes when the line has ended.</returns>
    public async Task RunLineAsync(string line)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(line);
        using var sent = new RunningLine(line);
        this.LineSent?.Invoke(this, new(line));
        var replies = await this.AnswerAsync(sent).ConfigureAwait(true);
        _ = this.running.Remove(sent);
        this.LineEnded?.Invoke(this, new(replies));
    }

    /// <summary>Sets a variable. The engine may bring the value back into its limits, so what counts is the one the catalog has afterwards.</summary>
    /// <param name="name">The variable's name.</param>
    /// <param name="value">The value, as one types it.</param>
    /// <returns>The engine's error, or <see langword="null"/> when it took the value. The catalog has the present value.</returns>
    public async Task<string?> SetAsync(string name, string value)
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        ArgumentNullException.ThrowIfNull(value);
        try
        {
            var answer = await this.engine.RunAsync(SetVariable, new JsonObject { ["name"] = name, ["value"] = value }, CancellationToken.None).ConfigureAwait(true);
            await this.Catalog.ReadAgainAsync(name).ConfigureAwait(true);
            return answer.Error?.Message;
        }
        catch (EngineCommandException exception)
        {
            return exception.Message;
        }
    }

    /// <inheritdoc />
    public void Dispose() => this.Catalog.Dispose();

    // What each command has said, then the error of the one that ended the line. A command that says nothing has its status.
    private static List<EngineReply> RepliesOf(EngineAnswer answer)
    {
        var commands = ((answer.Data as JsonObject)?["commands"]).Items().OfType<JsonObject>().ToArray();
        var replies = commands
            .Where(static command => command["output"] is not null || command["error"] is null)
            .Select(static command => new EngineReply(command["output"]?.Text() ?? $"{command["command"].Text()}: {command["status"].Text()}", EngineReplyKind.Done) { Data = DataOf(command) })
            .ToList();
        if (answer.Error is { } error)
        {
            var failed = commands.LastOrDefault(static command => command["error"] is not null);
            replies.Add(new(error.Message, error.Code == EngineError.CalledOffCode ? EngineReplyKind.CalledOff : EngineReplyKind.Failed) { Data = DataOf(failed) });
        }

        return replies;
    }

    private static string DataOf(JsonObject? command) => command?["data"]?.ToJsonString(IndentedJson) ?? string.Empty;

    private async Task<IReadOnlyList<EngineReply>> AnswerAsync(RunningLine sent)
    {
        try
        {
            var answering = this.engine.RunAsync(RunLine, new JsonObject { ["line"] = sent.Line }, sent.CancellationToken);
            await this.ShowWhenSlowAsync(sent, answering).ConfigureAwait(true);
            return RepliesOf(await answering.ConfigureAwait(true));
        }
        catch (OperationCanceledException) when (sent.CancellationToken.IsCancellationRequested)
        {
            return (EngineReply[])[new("The line was called off before it was sent.", EngineReplyKind.CalledOff)];
        }
        catch (EngineCommandException exception)
        {
            return (EngineReply[])[new(exception.Message, EngineReplyKind.Failed)];
        }
    }

    private async Task ShowWhenSlowAsync(RunningLine sent, Task answering)
    {
        using var answered = new CancellationTokenSource();
        if (await Task.WhenAny(answering, Task.Delay(RunningAfter, this.time, answered.Token)).ConfigureAwait(true) != answering)
        {
            this.running.Add(sent);
        }

        await answered.CancelAsync().ConfigureAwait(true);
    }
}
