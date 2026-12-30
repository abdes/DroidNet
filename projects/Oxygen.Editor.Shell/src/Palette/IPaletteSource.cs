// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>Gives the command palette its entries, and runs the lines typed in it.</summary>
/// <remarks>
/// The project session registers it, and the palette of each of its windows uses it, on the UI thread. The palette asks for
/// entries at every key, so a source answers from what it knows already.
/// </remarks>
public interface IPaletteSource
{
    /// <summary>Occurs when the prompt, the entries of a line, or whether a line can run may have changed.</summary>
    public event EventHandler? Changed;

    /// <summary>Gets what an empty line shows: what can be typed, or why nothing can.</summary>
    public string Prompt { get; }

    /// <summary>Gets a value indicating whether the source runs lines now.</summary>
    public bool TakesLines { get; }

    /// <summary>Tells the source that a palette is open. Until it goes, its lines go where the source says now.</summary>
    /// <returns>What the palette disposes when it goes.</returns>
    public IDisposable Open();

    /// <summary>Creates what the palette shows before its line, such as a choice of where the lines go.</summary>
    /// <returns>A new element, or <see langword="null"/> when there is nothing to show.</returns>
    public UIElement? CreateHeader();

    /// <summary>Completes the word at the cursor. This helps typing, and does not decide what the line means.</summary>
    /// <param name="line">The line.</param>
    /// <param name="cursor">The position of the cursor in it.</param>
    /// <returns>The entries for the word.</returns>
    public PaletteCompletion Complete(string line, int cursor);

    /// <summary>Runs a line and returns at once. What becomes of it is the affair of the source.</summary>
    /// <param name="line">The whole line, as it was typed.</param>
    public void Run(string line);
}
