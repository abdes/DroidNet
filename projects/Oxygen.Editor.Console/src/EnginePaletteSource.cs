// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using Microsoft.UI.Xaml;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.Shell.Palette;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Console;

/// <summary>
/// The engine's commands and variables in the command palette: it completes their names, then the values that a variable or
/// a parameter accepts, and gives the line to the console of the engine it is typed for. It also has the dialog of the
/// variables.
/// </summary>
/// <remarks>It looks for the word at the cursor and nothing more: what a line means, the engine decides.</remarks>
internal sealed class EnginePaletteSource : IPaletteSource, IDisposable
{
    // What the palette calls the dialog of the variables.
    private const string DialogName = "Engine variables";

    private readonly EngineConsoles consoles;
    private readonly PaletteEntry dialog;

    /// <summary>Initializes a new instance of the <see cref="EnginePaletteSource"/> class.</summary>
    /// <param name="consoles">The consoles of the session's engines.</param>
    /// <param name="variables">Shows the dialog of the variables.</param>
    public EnginePaletteSource(EngineConsoles consoles, IEngineVariables variables)
    {
        this.consoles = consoles;
        this.dialog = new(DialogName, string.Empty)
        {
            Detail = "dialog",
            Help = "See and change every variable of the engine",
            Open = window => _ = variables.ShowAsync(window, onlyChanged: false),
        };
        consoles.KnowledgeChanged += this.OnKnowledgeChanged;
        consoles.PropertyChanged += this.OnConsolesPropertyChanged;
    }

    /// <inheritdoc />
    public event EventHandler? Changed;

    /// <inheritdoc />
    public string Prompt => (this.consoles.Current.IsAvailable, this.consoles.Target) switch
    {
        (true, _) => "Type a command or a variable",
        (_, EngineTarget.Game) => "The game has ended",
        _ => "The editor's engine is not running",
    };

    /// <inheritdoc />
    public bool TakesLines => this.consoles.Current.IsAvailable;

    /// <inheritdoc />
    public IDisposable Open() => this.consoles.HoldTarget();

    /// <inheritdoc />
    public UIElement CreateHeader() => new EngineTargetSwitch(this.consoles);

    /// <inheritdoc />
    public PaletteCompletion Complete(string line, int cursor)
    {
        var end = line.IndexOfAny([' ', ';'], cursor);
        var word = new Word(
            line[..cursor].LastIndexOfAny([' ', ';']) + 1,
            end < 0 ? line.Length : end);
        var before = line[(line[..word.Start].LastIndexOf(';', StringComparison.Ordinal) + 1)..word.Start].Split(' ', StringSplitOptions.RemoveEmptyEntries);
        var typed = line[word.Start..cursor];
        if (before.Length == 0)
        {
            // The name brings its own space, and takes the place of the one that is there.
            var hasSpace = word.End < line.Length && line[word.End] == ' ';
            return this.CompleteName(hasSpace ? word with { End = word.End + 1 } : word, typed);
        }

        // The one name with a space in it, so it is the whole line.
        if (DialogName.StartsWith(line, StringComparison.OrdinalIgnoreCase))
        {
            return new(0, line.Length, line, (PaletteEntry[])[this.dialog], string.Empty);
        }

        var catalog = this.consoles.Current.Catalog;
        if (catalog.Variables.TryGetValue(before[0], out var variable))
        {
            return before.Length == 1 ? CompleteValue(variable, word, typed) : PaletteCompletion.None;
        }

        return catalog.Commands.ContainsKey(before[0]) && catalog.ParametersOf(before[0]) is { Count: > 0 } parameters
            ? CompleteParameter(before[0], parameters, before.Length - 1, word, typed)
            : PaletteCompletion.None;
    }

    /// <inheritdoc />
    public void Run(string line) => _ = this.consoles.Current.RunLineAsync(line);

    /// <inheritdoc />
    public void Dispose()
    {
        this.consoles.KnowledgeChanged -= this.OnKnowledgeChanged;
        this.consoles.PropertyChanged -= this.OnConsolesPropertyChanged;
    }

    private static PaletteCompletion CompleteValue(EngineVariable variable, Word word, string typed)
        => word.With(
            typed,
            Choices(variable.Choices, typed, choice => string.Equals(choice, variable.Default, StringComparison.Ordinal) ? "default" : string.Empty),
            string.Join(" · ", new[] { $"now {variable.Value}", $"default {variable.Default}", variable.Limits }.Where(static text => text.Length > 0)));

    private static PaletteCompletion CompleteParameter(string command, IReadOnlyList<EngineParameter> parameters, int index, Word word, string typed)
    {
        var usage = string.Join(' ', parameters.Select(static parameter => parameter.IsRequired ? $"<{parameter.Name}>" : $"[{parameter.Name}]"));
        var parameter = index < parameters.Count ? parameters[index] : null;
        return word.With(
            typed,
            Choices(parameter?.Choices ?? [], typed, static _ => string.Empty),
            parameter is { Help.Length: > 0 } ? $"{command} {usage} · {parameter.Name}: {parameter.Help}" : $"{command} {usage}");
    }

    private static List<PaletteEntry> Choices(IReadOnlyList<string> choices, string typed, Func<string, string> detailOf)
        =>
        [
            .. choices
                .Where(choice => choice.StartsWith(typed, StringComparison.OrdinalIgnoreCase) && !string.Equals(choice, typed, StringComparison.Ordinal))
                .Select(choice => new PaletteEntry(choice, choice) { Detail = detailOf(choice) }),
        ];

    private static PaletteEntry EntryOf(EngineVariable variable)
        => new(variable.Name, variable.Name + ' ')
        {
            Detail = variable.Value,
            Help = string.Join('\n', new[] { variable.Help, $"Default {variable.Default}", variable.Limits }.Where(static text => text.Length > 0)),
        };

    // The dialog comes first, then the names that begin with what was typed. The space after a name leads to its values.
    private PaletteCompletion CompleteName(Word word, string typed)
    {
        var catalog = this.consoles.Current.Catalog;
        var entries = catalog.Commands.Values
            .Select(static command => new PaletteEntry(command.Name, command.Name + ' ') { Detail = "command", Help = command.Help })
            .Concat(catalog.Variables.Values.Select(EntryOf))
            .Where(entry => entry.Name.Contains(typed, StringComparison.OrdinalIgnoreCase))
            .OrderBy(entry => !entry.Name.StartsWith(typed, StringComparison.OrdinalIgnoreCase))
            .ThenBy(static entry => entry.Name, StringComparer.Ordinal);
        PaletteEntry[] dialogs = DialogName.Split(' ').Any(part => part.StartsWith(typed, StringComparison.OrdinalIgnoreCase)) ? [this.dialog] : [];
        return word.With(typed, (PaletteEntry[])[.. dialogs, .. entries], string.Empty);
    }

    private void OnKnowledgeChanged(object? sender, EventArgs args) => this.Changed?.Invoke(this, EventArgs.Empty);

    private void OnConsolesPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(EngineConsoles.Current))
        {
            this.Changed?.Invoke(this, EventArgs.Empty);
        }
    }

    // Where the word at the cursor is in its line.
    private sealed record Word(int Start, int End)
    {
        public PaletteCompletion With(string typed, IReadOnlyList<PaletteEntry> entries, string note)
            => new(this.Start, this.End - this.Start, typed, entries, note);
    }
}
