// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>
/// What is known of one engine's commands and variables. All of it is asked for once, when the engine becomes available;
/// after that, only the variables that somebody has set are read again.
/// </summary>
/// <remarks>It is used on the UI thread.</remarks>
public sealed partial class EngineCatalog : IDisposable
{
    private const string ListCommands = "cmd.list";
    private const string DescribeCommand = "cmd.describe";
    private const string ListVariables = "cvar.list";
    private const string GetVariable = "cvar.get";
    private const string SetVariable = "cvar.set";
    private const string LoadVariables = "ngin.cvars.load";

    private readonly IEngineCommands engine;
    private readonly ILogger logger;
    private readonly Dictionary<string, EngineCommand> commands = [with(StringComparer.Ordinal)];
    private readonly Dictionary<string, EngineVariable> variables = [with(StringComparer.Ordinal)];

    // The parameters of the commands that were asked for; null until the engine has answered.
    private readonly Dictionary<string, IReadOnlyList<EngineParameter>?> parameters = [with(StringComparer.Ordinal)];

    // The last question about each variable: an answer to an earlier one is old.
    private readonly Dictionary<string, int> questions = [with(StringComparer.Ordinal)];
    private int lastQuestion;

    // Counts the engines: the answer of one that has ended is not about the next.
    private int run;

    /// <summary>Initializes a new instance of the <see cref="EngineCatalog"/> class.</summary>
    /// <param name="engine">The engine.</param>
    /// <param name="logger">The logger.</param>
    internal EngineCatalog(IEngineCommands engine, ILogger logger)
    {
        this.engine = engine;
        this.logger = logger;
        engine.AvailabilityChanged += this.OnAvailabilityChanged;
        engine.CommandRan += this.OnCommandRan;
        if (engine.IsAvailable)
        {
            _ = this.AskAsync(this.LoadAsync);
        }
    }

    /// <summary>Occurs when more is known, and when the engine is there or gone.</summary>
    public event EventHandler? Changed;

    /// <summary>Occurs after a command has set a variable, whoever sent it, once its new value is known.</summary>
    public event EventHandler<EngineVariableEventArgs>? VariableSet;

    /// <summary>Gets the commands, by name.</summary>
    public IReadOnlyDictionary<string, EngineCommand> Commands => this.commands;

    /// <summary>Gets the variables, by name.</summary>
    public IReadOnlyDictionary<string, EngineVariable> Variables => this.variables;

    /// <summary>Gets what a command takes, in the order of its line. The first time, this asks the engine.</summary>
    /// <param name="command">The command's name.</param>
    /// <returns>The parameters, or <see langword="null"/> until the engine has told them; <see cref="Changed"/> then occurs.</returns>
    public IReadOnlyList<EngineParameter>? ParametersOf(string command)
    {
        if (this.parameters.TryGetValue(command, out var known))
        {
            return known;
        }

        this.parameters[command] = null;
        _ = this.AskAsync(current => this.DescribeAsync(command, current));
        return this.parameters.GetValueOrDefault(command);
    }

    /// <summary>Reads variables again that something else than a command has set, or that must be known at once.</summary>
    /// <param name="names">Their names.</param>
    /// <returns>A task that completes when their values are known, or when there is no engine to tell them.</returns>
    public Task ReadAgainAsync(params string[] names) => this.AskAsync(current => this.ReadVariablesAsync(names, current));

    /// <inheritdoc />
    public void Dispose()
    {
        this.run++;
        this.engine.AvailabilityChanged -= this.OnAvailabilityChanged;
        this.engine.CommandRan -= this.OnCommandRan;
    }

    private static EngineParameter ReadParameter(JsonNode? name, JsonObject? schema)
    {
        var parameter = name.Text();
        var told = (schema?["properties"] as JsonObject)?[parameter] as JsonObject;
        var choices = told?["enum"].Items().Select(static value => value.Text()).ToArray() ?? [];
        return new(
            parameter,
            told?["description"].Text() ?? string.Empty,
            schema?["required"].Items().Any(value => string.Equals(value.Text(), parameter, StringComparison.Ordinal)) == true,
            choices.Length == 0 && string.Equals(told?["type"].Text(), "boolean", StringComparison.Ordinal) ? ["true", "false"] : choices);
    }

    private void OnAvailabilityChanged(object? sender, EventArgs args)
    {
        this.run++;
        this.commands.Clear();
        this.variables.Clear();
        this.parameters.Clear();
        this.questions.Clear();
        this.Changed?.Invoke(this, EventArgs.Empty);
        if (this.engine.IsAvailable)
        {
            _ = this.AskAsync(this.LoadAsync);
        }
    }

    private void OnCommandRan(object? sender, CommandRanEventArgs args)
    {
        var names = args.Commands.Any(static command => string.Equals(command.Name, LoadVariables, StringComparison.Ordinal))
            ? [.. this.variables.Keys]
            : args.Commands
                .Where(static command => string.Equals(command.Name, SetVariable, StringComparison.Ordinal))
                .Select(static command => command.Arguments["name"].Text())
                .Distinct(StringComparer.Ordinal)
                .ToArray();
        if (names.Length > 0)
        {
            _ = this.AskAsync(current => this.ReadSetVariablesAsync(names, current));
        }
    }

    private async Task ReadSetVariablesAsync(string[] names, int current)
    {
        await this.ReadVariablesAsync(names, current).ConfigureAwait(true);
        if (current != this.run)
        {
            return;
        }

        foreach (var name in names)
        {
            if (this.variables.TryGetValue(name, out var variable))
            {
                this.VariableSet?.Invoke(this, new(variable));
            }
        }
    }

    // An engine that ends while it is asked is no failure: what was known of it goes with it.
    private async Task AskAsync(Func<int, Task> ask)
    {
        try
        {
            await ask(this.run).ConfigureAwait(true);
        }
        catch (EngineCommandException exception)
        {
            this.LogEngineGone(exception.Message);
        }
    }

    private async Task LoadAsync(int current)
    {
        var askedCommands = this.engine.RunAsync(ListCommands, arguments: null, CancellationToken.None);
        var askedVariables = this.engine.RunAsync(ListVariables, arguments: null, CancellationToken.None);
        var answers = await Task.WhenAll(askedCommands, askedVariables).ConfigureAwait(true);
        if (current != this.run)
        {
            return;
        }

        foreach (var command in answers[0].Data.Items().OfType<JsonObject>())
        {
            var name = command["name"].Text();
            var obstacle = command["disabled"].Text();
            this.commands[name] = new(name, obstacle.Length == 0 ? command["help"].Text() : $"{command["help"].Text()}\nNot now: {obstacle}");
        }

        await this.ReadVariablesAsync((string[])[.. answers[1].Data.Items().OfType<JsonObject>().Select(static variable => variable["name"].Text())], current).ConfigureAwait(true);
        if (current == this.run)
        {
            this.LogLoaded(this.commands.Count, this.variables.Count);
        }
    }

    // The questions go out together, and the engine answers all of them in the frame that follows.
    private async Task ReadVariablesAsync(IReadOnlyList<string> names, int current)
    {
        await Task.WhenAll(names.Select(name => this.ReadVariableAsync(name, current))).ConfigureAwait(true);
        if (current == this.run)
        {
            this.Changed?.Invoke(this, EventArgs.Empty);
        }
    }

    private async Task ReadVariableAsync(string name, int current)
    {
        var question = ++this.lastQuestion;
        this.questions[name] = question;
        var answer = await this.engine.RunAsync(GetVariable, new JsonObject { ["name"] = name }, CancellationToken.None).ConfigureAwait(true);
        if (current == this.run && this.questions[name] == question && answer is { Error: null, Data: JsonObject told })
        {
            this.variables[name] = EngineVariable.Read(name, told);
        }
    }

    private async Task DescribeAsync(string command, int current)
    {
        var answer = await this.engine.RunAsync(DescribeCommand, new JsonObject { ["name"] = command }, CancellationToken.None).ConfigureAwait(true);
        if (current != this.run)
        {
            return;
        }

        var schema = answer.Data is JsonObject told ? told["params"] as JsonObject : null;
        this.parameters[command] = (EngineParameter[])[.. ((answer.Data as JsonObject)?["positional"]).Items().Select(name => ReadParameter(name, schema))];
        this.Changed?.Invoke(this, EventArgs.Empty);
    }
}
