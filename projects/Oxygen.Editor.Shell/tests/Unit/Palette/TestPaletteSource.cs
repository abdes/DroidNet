// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Oxygen.Editor.Shell.Palette;

namespace Oxygen.Editor.Shell.Unit.Tests.Palette;

/// <summary>A palette source that completes a few names and remembers the lines it was given.</summary>
/// <param name="names">The names.</param>
internal sealed class TestPaletteSource(params string[] names) : IPaletteSource
{
    /// <inheritdoc />
    public event EventHandler? Changed;

    /// <inheritdoc />
    public string Prompt { get; private set; } = "Type a name";

    /// <inheritdoc />
    public bool TakesLines { get; private set; } = true;

    /// <summary>Gets how many palettes are open.</summary>
    public int OpenCount { get; private set; }

    /// <summary>Gets the lines that were run.</summary>
    public List<string> Ran { get; } = [];

    /// <summary>Gets or sets the entry that opens something, which is offered for the first letter of its name.</summary>
    public PaletteEntry? Opening { get; set; }

    /// <summary>Gets a value indicating whether a palette was open when the last line was run.</summary>
    public bool WasOpenWhenRun { get; private set; }

    /// <inheritdoc />
    public IDisposable Open()
    {
        this.OpenCount++;
        return new Opened(this);
    }

    /// <inheritdoc />
    public UIElement? CreateHeader() => null;

    /// <inheritdoc />
    public PaletteCompletion Complete(string line, int cursor)
    {
        var typed = line[..cursor];
        if (this.Opening is { } opening && opening.Name.StartsWith(typed, StringComparison.OrdinalIgnoreCase))
        {
            return new PaletteCompletion(0, line.Length, typed, (PaletteEntry[])[opening], string.Empty);
        }

        return typed.Contains(' ', StringComparison.Ordinal)
            ? PaletteCompletion.None
            : new PaletteCompletion(0, line.Length, typed, (PaletteEntry[])[.. names.Where(name => name.Contains(typed, StringComparison.Ordinal)).Select(static name => new PaletteEntry(name, name + ' ') { Help = "What it is for" })], string.Empty);
    }

    /// <inheritdoc />
    public void Run(string line)
    {
        this.WasOpenWhenRun = this.OpenCount > 0;
        this.Ran.Add(line);
    }

    /// <summary>Takes no lines from now on.</summary>
    /// <param name="prompt">Why.</param>
    public void Stop(string prompt)
    {
        this.Prompt = prompt;
        this.TakesLines = false;
        this.Changed?.Invoke(this, EventArgs.Empty);
    }

    private sealed class Opened(TestPaletteSource source) : IDisposable
    {
        public void Dispose() => source.OpenCount--;
    }
}
