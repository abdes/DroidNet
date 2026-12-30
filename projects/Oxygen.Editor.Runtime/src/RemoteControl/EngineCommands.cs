// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>The commands of one engine over its remote control connection, which its owner gives and takes away.</summary>
/// <remarks>Every member is used on the UI thread.</remarks>
/// <param name="shutDown">
/// Shuts the engine down in order, for who owns it. The engine is then never told to quit: it would end by itself, under the
/// viewports that still show its pictures. Without it, the engine belongs to another program and quits as it is told.
/// </param>
public sealed class EngineCommands(Func<Task>? shutDown = null) : IEngineCommands
{
    private const string Quit = "ngin.quit";
    private const string RunLine = "cmd.run";

    private RemoteControlClient? client;

    /// <inheritdoc />
    public event EventHandler? AvailabilityChanged;

    /// <inheritdoc />
    public event EventHandler<CommandRanEventArgs>? CommandRan;

    /// <inheritdoc />
    public bool IsAvailable => this.client is not null;

    /// <inheritdoc />
    public Task<EngineAnswer> RunAsync(string command, JsonObject? arguments, CancellationToken cancellationToken)
    {
        if (this.client is not { } connected)
        {
            return Task.FromException<EngineAnswer>(new EngineCommandException(EngineCommandException.ConnectionClosedCode, "The engine is not running.", data: null));
        }

        return shutDown is not null && LineBeforeQuit(command, arguments) is { } before
            ? QuitAsync(connected, shutDown, before, cancellationToken)
            : connected.RunAsync(command, arguments, cancellationToken);
    }

    /// <summary>Takes the connection of an engine that runs.</summary>
    /// <param name="connected">The connection; its owner keeps it, and closes it.</param>
    public void Connect(RemoteControlClient connected)
    {
        ArgumentNullException.ThrowIfNull(connected);
        this.client = connected;
        this.AvailabilityChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Gives the connection back, when the engine ends.</summary>
    public void Disconnect()
    {
        if (this.client is null)
        {
            return;
        }

        this.client = null;
        this.AvailabilityChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Tells of an event of the connection, which matters when it is about commands.</summary>
    /// <param name="received">The event.</param>
    public void Observe(RemoteEvent received)
    {
        ArgumentNullException.ThrowIfNull(received);
        if (string.Equals(received.Topic, RemoteEvent.CommandTopic, StringComparison.Ordinal))
        {
            this.CommandRan?.Invoke(this, CommandRanEventArgs.Read(received));
        }
    }

    // What a line runs before it quits; null when it does not quit. What stands after the quit has no engine to run in.
    private static string? LineBeforeQuit(string command, JsonObject? arguments)
    {
        if (string.Equals(command, Quit, StringComparison.Ordinal))
        {
            return string.Empty;
        }

        if (!string.Equals(command, RunLine, StringComparison.Ordinal))
        {
            return null;
        }

        var line = arguments?["line"].Text() ?? string.Empty;
        var steps = line.Split(';');
        var quit = Array.FindIndex(steps, static step => string.Equals(step.Trim(), Quit, StringComparison.Ordinal));
        return quit < 0 ? null : string.Join(';', steps[..quit]).Trim();
    }

    // As with any line, a command that fails ends it: the engine then goes on.
    private static async Task<EngineAnswer> QuitAsync(RemoteControlClient connected, Func<Task> shutDown, string before, CancellationToken cancellationToken)
    {
        var commands = new JsonArray();
        if (before.Length > 0)
        {
            var answer = await connected.RunAsync(RunLine, new JsonObject { ["line"] = before }, cancellationToken).ConfigureAwait(true);
            if (answer.Error is not null)
            {
                return answer;
            }

            commands = (answer.Data as JsonObject)?["commands"]?.DeepClone() as JsonArray ?? commands;
        }

        await shutDown().ConfigureAwait(true);
        commands.Add(new JsonObject { ["command"] = Quit, ["status"] = "Ok", ["output"] = "The editor has shut its engine down." });
        return new(new JsonObject { ["data"] = new JsonObject { ["commands"] = commands } }, Error: null);
    }
}
