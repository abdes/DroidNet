// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Oxygen.Editor.Shell.Commands;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>
/// The command palette of a window: when it shows, its line, and the rows under it. It runs
/// <see cref="ShellCommands.CommandPalette"/>, which shows it and lets it go.
/// </summary>
/// <remarks>
/// The palette goes after every line, a good one as a bad one, and its source runs the line. A window without a source has
/// no palette.
/// </remarks>
public sealed partial class PaletteViewModel : ObservableObject, ICommandHandler, IDisposable
{
    /// <summary>How many of the lines typed before an empty line offers.</summary>
    internal const int RecentLines = 5;

    private readonly WindowId window;
    private readonly PaletteHistory history;
    private readonly IPaletteSource? source;
    private readonly IDisposable registration;
    private IDisposable? opened;
    private PaletteCompletion completion = PaletteCompletion.None;
    private int recalled;
    private bool isTyping;

    /// <summary>Initializes a new instance of the <see cref="PaletteViewModel"/> class.</summary>
    /// <param name="window">The window.</param>
    /// <param name="commands">The window's commands.</param>
    /// <param name="history">The lines typed before.</param>
    /// <param name="source">What gives the entries and runs the lines, if the session has it.</param>
    public PaletteViewModel(WindowId window, ICommandService commands, PaletteHistory history, IPaletteSource? source = null)
    {
        ArgumentNullException.ThrowIfNull(commands);
        this.window = window;
        this.history = history;
        this.source = source;
        this.registration = commands.Register(this);
        this.source?.Changed += this.OnSourceChanged;
    }

    /// <summary>Gets a value indicating whether the palette shows.</summary>
    [ObservableProperty]
    public partial bool IsOpen { get; private set; }

    /// <summary>Gets the line.</summary>
    [ObservableProperty]
    public partial string Line { get; private set; } = string.Empty;

    /// <summary>Gets the position of the cursor in the line; it changes before the line does.</summary>
    public int Cursor { get; private set; }

    /// <summary>Gets the rows under the line.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasRows))]
    public partial IReadOnlyList<PaletteRow> Rows { get; private set; } = [];

    /// <summary>Gets a value indicating whether there are rows.</summary>
    public bool HasRows => this.Rows.Count > 0;

    /// <summary>Gets the index of the row that the arrow keys have reached, or -1.</summary>
    [ObservableProperty]
    public partial int SelectedIndex { get; private set; } = -1;

    /// <summary>Gets what there is to know about the word at the cursor; empty for nothing.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasNote))]
    public partial string Note { get; private set; } = string.Empty;

    /// <summary>Gets a value indicating whether there is a note.</summary>
    public bool HasNote => this.Note.Length > 0;

    /// <summary>Gets what an empty line shows.</summary>
    [ObservableProperty]
    public partial string Prompt { get; private set; } = string.Empty;

    /// <summary>Gets a value indicating whether a line can run now.</summary>
    [ObservableProperty]
    public partial bool TakesLines { get; private set; }

    // The arrow keys go through the rows while a word is typed. On an empty line, Down goes to them, and Up brings the lines
    // typed before.
    private bool IsCompleting => this.isTyping && this.HasRows;

    /// <inheritdoc/>
    public bool CanExecute(string commandId)
        => this.source is not null && string.Equals(commandId, ShellCommands.CommandPalette.Id, StringComparison.Ordinal);

    /// <inheritdoc/>
    public Task ExecuteAsync(string commandId)
    {
        if (this.IsOpen)
        {
            this.Close();
        }
        else
        {
            this.Open();
        }

        return Task.CompletedTask;
    }

    /// <summary>Creates what the source shows before the line.</summary>
    /// <returns>The element, if the source has one.</returns>
    public UIElement? CreateHeader() => this.source?.CreateHeader();

    /// <summary>Lets the palette go. Nothing has run.</summary>
    public void Close()
    {
        if (!this.IsOpen)
        {
            return;
        }

        this.IsOpen = false;
        this.opened?.Dispose();
        this.opened = null;
    }

    /// <summary>Takes what was typed.</summary>
    /// <param name="line">The line.</param>
    /// <param name="cursor">The position of the cursor in it.</param>
    public void Edit(string line, int cursor)
    {
        ArgumentNullException.ThrowIfNull(line);
        var isSameLine = string.Equals(line, this.Line, StringComparison.Ordinal);
        if (isSameLine && cursor == this.Cursor)
        {
            return;
        }

        this.SetLine(line, cursor, typing: isSameLine ? this.isTyping : line.Length > 0);
        this.recalled = this.history.Lines.Count;
    }

    /// <summary>Goes to the next or the previous row, or through the lines typed before when no row is reached or typed for.</summary>
    /// <param name="step">1 for down, -1 for up.</param>
    public void Move(int step)
    {
        if (this.IsCompleting || this.SelectedIndex >= 0 || (step > 0 && this.Line.Length == 0 && this.HasRows))
        {
            this.SelectedIndex = this.SelectedIndex < 0 && step < 0
                ? this.Rows.Count - 1
                : (this.SelectedIndex + step + this.Rows.Count) % this.Rows.Count;
            return;
        }

        this.recalled = Math.Clamp(this.recalled + step, 0, this.history.Lines.Count);
        var line = this.recalled < this.history.Lines.Count ? this.history.Lines[this.recalled] : string.Empty;
        this.SetLine(line, line.Length, typing: false);
    }

    /// <summary>Completes the word with the row that the arrow keys have reached, or with the first for what was typed.</summary>
    public void Take()
    {
        if (this.IsCompleting || this.SelectedIndex >= 0)
        {
            this.Take(this.Rows[Math.Max(0, this.SelectedIndex)]);
        }
    }

    /// <summary>
    /// Takes the row that the arrow keys have reached, as a click does. Without one, it opens the entry whose whole name was
    /// typed, or runs the line.
    /// </summary>
    public void Enter()
    {
        if (this.SelectedIndex >= 0)
        {
            this.Choose(this.Rows[this.SelectedIndex]);
        }
        else if (this.Rows.FirstOrDefault(row => row.Entry.Open is not null && string.Equals(row.Entry.Name, this.Line.Trim(), StringComparison.OrdinalIgnoreCase)) is { } named)
        {
            this.Take(named);
        }
        else
        {
            this.Run(this.Line);
        }
    }

    /// <summary>Takes a row: a line typed before runs again, an entry completes the word.</summary>
    /// <param name="row">The row.</param>
    public void Choose(PaletteRow row)
    {
        ArgumentNullException.ThrowIfNull(row);
        if (row.IsRecent)
        {
            this.Run(row.Entry.Insertion);
        }
        else
        {
            this.Take(row);
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.source?.Changed -= this.OnSourceChanged;
        this.registration.Dispose();
        this.Close();
    }

    private void Open()
    {
        this.opened = this.source!.Open();
        this.recalled = this.history.Lines.Count;
        this.SetLine(string.Empty, 0, typing: false);
        this.IsOpen = true;
    }

    // The source gets the line while the palette still holds where its lines go.
    private void Run(string line)
    {
        if (!this.TakesLines || string.IsNullOrWhiteSpace(line))
        {
            return;
        }

        var typed = line.Trim();
        this.history.Add(typed);
        this.source!.Run(typed);
        this.Close();
    }

    private void Take(PaletteRow row)
    {
        if (row.Entry.Open is { } open)
        {
            this.Close();
            open(this.window);
            return;
        }

        var line = this.Line.Remove(this.completion.Start, this.completion.Length).Insert(this.completion.Start, row.Entry.Insertion);
        this.SetLine(line, this.completion.Start + row.Entry.Insertion.Length, typing: true);
    }

    private void SetLine(string line, int cursor, bool typing)
    {
        this.isTyping = typing;
        this.Cursor = cursor;
        this.Line = line;
        this.Refresh(selected: null);
    }

    private void OnSourceChanged(object? sender, EventArgs args)
    {
        if (this.IsOpen)
        {
            this.Refresh(this.SelectedIndex >= 0 ? this.Rows[this.SelectedIndex] : null);
        }
    }

    // An empty line offers the lines typed before, then everything that the source knows.
    private void Refresh(PaletteRow? selected)
    {
        this.Prompt = this.source!.Prompt;
        this.TakesLines = this.source.TakesLines;
        var isEmpty = this.Line.Length == 0;
        this.completion = this.TakesLines && (this.isTyping || isEmpty) ? this.source.Complete(this.Line, this.Cursor) : PaletteCompletion.None;
        this.Note = this.completion.Note;
        this.SelectedIndex = -1;
        var recent = this.TakesLines && isEmpty ? this.history.Lines.Reverse().Take(RecentLines) : [];
        List<PaletteRow> rows =
        [
            .. recent.Select(static line => new PaletteRow(new PaletteEntry(line, line) { Detail = "recent" }, string.Empty, IsRecent: true)),
            .. this.completion.Entries.Select(entry => new PaletteRow(entry, this.completion.Typed, IsRecent: false)),
        ];
        this.Rows = rows;
        if (selected is not null)
        {
            this.SelectedIndex = rows.FindIndex(row => row.IsRecent == selected.IsRecent && string.Equals(row.Entry.Name, selected.Entry.Name, StringComparison.Ordinal));
        }
    }
}
