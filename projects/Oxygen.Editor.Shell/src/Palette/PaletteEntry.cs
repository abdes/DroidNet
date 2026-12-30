// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Shell.Palette;

/// <summary>One completion of the word at the cursor.</summary>
/// <param name="Name">What the list shows.</param>
/// <param name="Insertion">What takes the place of the word.</param>
public sealed record PaletteEntry(string Name, string Insertion)
{
    /// <summary>Gets the short text at the end of the row, such as a variable's value.</summary>
    public string Detail { get; init; } = string.Empty;

    /// <summary>Gets what the entry is for, which its tooltip tells.</summary>
    public string Help { get; init; } = string.Empty;
}
