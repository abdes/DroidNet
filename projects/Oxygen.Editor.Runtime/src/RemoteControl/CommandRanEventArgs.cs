// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>Commands have run in an engine, whoever sent them.</summary>
/// <param name="commands">The commands, in the order in which they ran.</param>
public sealed class CommandRanEventArgs(IReadOnlyList<RanCommand> commands) : EventArgs
{
    /// <summary>Gets the commands, in the order in which they ran.</summary>
    public IReadOnlyList<RanCommand> Commands { get; } = commands;

    /// <summary>Reads an event of the topic <see cref="RemoteEvent.CommandTopic"/>.</summary>
    /// <param name="received">The event.</param>
    /// <returns>The commands it tells.</returns>
    internal static CommandRanEventArgs Read(RemoteEvent received)
        => new(
        (RanCommand[])[
            .. (received.Data["commands"] as JsonArray ?? [])
                .OfType<JsonObject>()
                .Select(static command => new RanCommand(
                    command["command"]?.GetValue<string>() ?? string.Empty,
                    command["args"] as JsonObject ?? [])),
        ]);
}
