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
    // The words of the engine for types, origins and flags.
    private const string OnOffType = "Bool";
    private const string WholeNumberType = "Int";
    private const string NumberType = "Float";
    private const string UnchangedOrigin = "AppDefault";
    private const string KeptFlag = "Archive";
    private const string ReadOnlyFlag = "ReadOnly";
    private const string RestartFlag = "RequiresRestart";

    /// <summary>Gets what the value is.</summary>
    public EngineVariableKind Kind { get; init; } = EngineVariableKind.Text;

    /// <summary>Gets the id of the value's unit, as the scene components name it; empty without one.</summary>
    public string Unit { get; init; } = string.Empty;

    /// <summary>Gets the least the value can be, or <see langword="null"/> without such a limit.</summary>
    public double? Minimum { get; init; }

    /// <summary>Gets the most the value can be, or <see langword="null"/> without such a limit.</summary>
    public double? Maximum { get; init; }

    /// <summary>Gets the value that was set and is not in use yet, or <see langword="null"/> when none waits.</summary>
    public string? Pending { get; init; }

    /// <summary>Gets a value indicating whether nobody can set the variable.</summary>
    public bool IsReadOnly { get; init; }

    /// <summary>Gets a value indicating whether the engine keeps the value for its next start.</summary>
    public bool IsKept { get; init; }

    /// <summary>Gets a value indicating whether a new value is in use only after the engine has started again.</summary>
    public bool NeedsRestart { get; init; }

    /// <summary>Gets a value indicating whether somebody has set the variable: a program starts some with a value of its own.</summary>
    public bool IsSet { get; init; }

    /// <summary>Gets the value that was set last: the one that waits, or the present one.</summary>
    public string LatestValue => this.Pending ?? this.Value;

    /// <summary>Gets a value indicating whether somebody has changed the variable, and it is not back at its default.</summary>
    public bool IsChanged
        => (this.IsSet || this.Pending is not null) && !string.Equals(this.LatestValue, this.Default, StringComparison.Ordinal);

    /// <summary>Reads the answer of <c>cvar.get</c>.</summary>
    /// <param name="name">The variable's name.</param>
    /// <param name="told">The answer.</param>
    /// <returns>The variable.</returns>
    internal static EngineVariable Read(string name, JsonObject told)
    {
        var allowed = told["allowed_values"].Items().Select(static value => value.Text()).ToArray();
        var least = told["minimum"].Text();
        var most = told["maximum"].Text();
        var kind = KindOf(told["type"].Text());
        var flags = told["flags"].Text().Split('|');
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
            allowed.Length == 0 && kind == EngineVariableKind.OnOff ? ["true", "false"] : allowed)
        {
            Kind = kind,
            Unit = told["unit"].Text(),
            Minimum = told["minimum"].Number(),
            Maximum = told["maximum"].Number(),
            Pending = (told["restart"] ?? told["latched"])?.Text(),
            IsReadOnly = flags.Contains(ReadOnlyFlag, StringComparer.Ordinal),
            IsKept = flags.Contains(KeptFlag, StringComparer.Ordinal),
            NeedsRestart = flags.Contains(RestartFlag, StringComparer.Ordinal),
            IsSet = !string.Equals(told["origin"].Text(), UnchangedOrigin, StringComparison.Ordinal),
        };
    }

    private static EngineVariableKind KindOf(string type) => type switch
    {
        OnOffType => EngineVariableKind.OnOff,
        WholeNumberType => EngineVariableKind.WholeNumber,
        NumberType => EngineVariableKind.Number,
        _ => EngineVariableKind.Text,
    };
}
