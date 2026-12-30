// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>What an engine tells of one of its variables.</summary>
/// <param name="Name">The name.</param>
/// <param name="Help">What it is for.</param>
/// <param name="Value">The present value, as one types it.</param>
/// <param name="Default">The value when nobody has changed it.</param>
/// <param name="Limits">The least and the most it can be; empty without limits.</param>
/// <param name="Choices">The values it accepts, when these are a few.</param>
public sealed record EngineVariable(string Name, string Help, string Value, string Default, string Limits, IReadOnlyList<string> Choices)
{
    // The type of a variable that is on or off, as the engine names it.
    private const string OnOffType = "Bool";

    /// <summary>Reads the answer of <c>cvar.get</c>.</summary>
    /// <param name="name">The variable's name.</param>
    /// <param name="told">The answer.</param>
    /// <returns>The variable.</returns>
    internal static EngineVariable Read(string name, JsonObject told)
    {
        var allowed = told["allowed_values"].Items().Select(static value => value.Text()).ToArray();
        var least = told["minimum"].Text();
        var most = told["maximum"].Text();
        return new(
            name,
            told["help"].Text(),
            told["value"].Text(),
            told["default"].Text(),
            (least.Length, most.Length) switch
            {
                (0, 0) => string.Empty,
                (_, 0) => $"at least {least}",
                (0, _) => $"at most {most}",
                _ => $"{least} to {most}",
            },
            allowed.Length == 0 && string.Equals(told["type"].Text(), OnOffType, StringComparison.Ordinal) ? ["true", "false"] : allowed);
    }
}
