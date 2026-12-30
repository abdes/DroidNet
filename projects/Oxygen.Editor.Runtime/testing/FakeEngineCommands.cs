// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using System.Text.Json.Nodes;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Runtime.Testing;

/// <summary>
/// An engine in memory that answers commands. A test says which commands and variables it has, starts and ends it, and
/// reads what was asked of it.
/// </summary>
/// <remarks>Every command is answered at once, except a line for which <see cref="OnLine"/> waits.</remarks>
public sealed class FakeEngineCommands : IEngineCommands
{
    private readonly Dictionary<string, JsonObject> commands = [with(StringComparer.Ordinal)];
    private readonly Dictionary<string, JsonObject> variables = [with(StringComparer.Ordinal)];
    private readonly List<RanCommand> requests = [];

    /// <inheritdoc />
    public event EventHandler? AvailabilityChanged;

    /// <inheritdoc />
    public event EventHandler<CommandRanEventArgs>? CommandRan;

    /// <inheritdoc />
    public bool IsAvailable { get; private set; }

    /// <summary>Gets every command that was asked of the engine, in order.</summary>
    public IReadOnlyList<RanCommand> Requests => this.requests;

    /// <summary>Gets or sets what the engine answers to a typed line; by default, that it worked and has nothing to tell.</summary>
    public Func<string, CancellationToken, Task<EngineAnswer>> OnLine { get; set; } = static (_, _) => Task.FromResult(new EngineAnswer(new JsonObject(), Error: null));

    /// <summary>Creates the answer to a line whose commands have all worked.</summary>
    /// <param name="outputs">What each command has said.</param>
    /// <returns>The answer.</returns>
    public static EngineAnswer Said(params string[] outputs)
        => new(new JsonObject { ["data"] = LineOf(outputs) }, Error: null);

    /// <summary>Creates the answer to a line of one command that has worked, as the engine describes it.</summary>
    /// <param name="command">The command's name.</param>
    /// <param name="output">What it has said, if anything.</param>
    /// <param name="data">Its data, if any.</param>
    /// <returns>The answer.</returns>
    public static EngineAnswer Ran(string command, string? output = null, JsonNode? data = null)
    {
        var described = new JsonObject { ["command"] = command, ["status"] = "Ok" };
        if (output is not null)
        {
            described["output"] = output;
        }

        if (data is not null)
        {
            described["data"] = data;
        }

        return new(new JsonObject { ["data"] = new JsonObject { ["commands"] = new JsonArray(described) } }, Error: null);
    }

    /// <summary>Creates the answer to a line that a command has ended.</summary>
    /// <param name="code">The number of the error.</param>
    /// <param name="message">The error.</param>
    /// <param name="outputs">What the commands before it have said.</param>
    /// <returns>The answer.</returns>
    public static EngineAnswer Failed(int code, string message, params string[] outputs)
        => new(Result: null, new EngineError(code, message, LineOf(outputs)));

    /// <summary>Gives the engine a command.</summary>
    /// <param name="name">The name.</param>
    /// <param name="help">What it does.</param>
    /// <param name="parameters">What it takes, in the order of its line; all of it is required.</param>
    public void AddCommand(string name, string help, params string[] parameters)
    {
        string[] names = [.. parameters];
        this.commands[name] = new JsonObject
        {
            ["name"] = name,
            ["help"] = help,
            ["positional"] = new JsonArray([.. names.Select(static parameter => (JsonNode)parameter)]),
            ["params"] = new JsonObject
            {
                ["type"] = "object",
                ["properties"] = new JsonObject(names.Select(static parameter => KeyValuePair.Create(parameter, (JsonNode?)new JsonObject { ["type"] = "integer" }))),
                ["required"] = new JsonArray([.. names.Select(static parameter => (JsonNode)parameter)]),
            },
        };
    }

    /// <summary>Gives the engine a variable, or a new value to one it has.</summary>
    /// <param name="name">The name.</param>
    /// <param name="help">What it is for.</param>
    /// <param name="value">The present value.</param>
    /// <param name="defaultValue">The value when nobody has changed it.</param>
    public void AddVariable(string name, string help, JsonValue value, JsonValue defaultValue)
    {
        ArgumentNullException.ThrowIfNull(value);
        this.variables[name] = new JsonObject
        {
            ["name"] = name,
            ["type"] = value.GetValueKind() switch
            {
                JsonValueKind.True or JsonValueKind.False => "Bool",
                JsonValueKind.String => "String",
                _ => "Float",
            },
            ["help"] = help,
            ["value"] = value,
            ["default"] = defaultValue,
        };
    }

    /// <summary>Lets a variable accept a few values only.</summary>
    /// <param name="name">The name.</param>
    /// <param name="allowed">The values.</param>
    public void Allow(string name, params string[] allowed)
        => this.variables[name]["allowed_values"] = new JsonArray([.. allowed.Select(static value => (JsonNode)value)]);

    /// <summary>Gives a variable its limits.</summary>
    /// <param name="name">The name.</param>
    /// <param name="minimum">The least value.</param>
    /// <param name="maximum">The most.</param>
    public void Limit(string name, double minimum, double maximum)
    {
        this.variables[name]["minimum"] = minimum;
        this.variables[name]["maximum"] = maximum;
    }

    /// <summary>Starts the engine.</summary>
    public void Start()
    {
        this.IsAvailable = true;
        this.AvailabilityChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Ends the engine. A line that waits is ended by the test, as the connection does.</summary>
    public void End()
    {
        this.IsAvailable = false;
        this.AvailabilityChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Sets a variable as somebody else does, and tells that this has run.</summary>
    /// <param name="name">The name.</param>
    /// <param name="value">The new value.</param>
    public void SetFromElsewhere(string name, JsonValue value)
    {
        ArgumentNullException.ThrowIfNull(value);
        this.variables[name]["value"] = value;
        this.CommandRan?.Invoke(this, new CommandRanEventArgs((RanCommand[])[new RanCommand("cvar.set", new JsonObject { ["name"] = name, ["value"] = value.DeepClone() })]));
    }

    /// <inheritdoc />
    public Task<EngineAnswer> RunAsync(string command, JsonObject? arguments, CancellationToken cancellationToken)
    {
        if (!this.IsAvailable)
        {
            return Task.FromException<EngineAnswer>(new EngineCommandException(EngineCommandException.ConnectionClosedCode, "The engine is not running.", data: null));
        }

        this.requests.Add(new RanCommand(command, arguments ?? []));
        var name = arguments?["name"]?.GetValue<string>() ?? string.Empty;
        return command switch
        {
            "cmd.run" => this.OnLine(arguments!["line"]!.GetValue<string>(), cancellationToken),
            "cmd.list" => Task.FromResult(List(this.commands.Values)),
            "cvar.list" => Task.FromResult(List(this.variables.Values)),
            "cmd.describe" => Task.FromResult(Describe(this.commands, name)),
            "cvar.get" => Task.FromResult(Describe(this.variables, name)),
            _ => throw new NotSupportedException($"The fake engine has no answer to {command}."),
        };
    }

    private static JsonObject LineOf(IEnumerable<string> outputs)
        => new() { ["commands"] = new JsonArray([.. outputs.Select(static output => (JsonNode)new JsonObject { ["output"] = output })]) };

    private static EngineAnswer List(IEnumerable<JsonObject> described)
        => new(
            new JsonObject
            {
                ["data"] = new JsonArray([.. described.Select(static one => (JsonNode)new JsonObject { ["name"] = one["name"]!.DeepClone(), ["help"] = one["help"]!.DeepClone() })]),
            },
            Error: null);

    private static EngineAnswer Describe(Dictionary<string, JsonObject> described, string name)
        => described.TryGetValue(name, out var found)
            ? new(new JsonObject { ["data"] = found.DeepClone() }, Error: null)
            : new(Result: null, new EngineError(-32601, $"unknown: {name}", Data: null));
}
