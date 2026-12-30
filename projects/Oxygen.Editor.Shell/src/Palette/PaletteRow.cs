// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Shell.Palette;

/// <summary>A row under the palette's line: an entry of its source, or a line that was typed before.</summary>
/// <param name="Entry">The entry.</param>
/// <param name="Typed">The part of its name that was typed.</param>
/// <param name="IsRecent">Whether the row is a line that was typed before.</param>
public sealed record PaletteRow(PaletteEntry Entry, string Typed, bool IsRecent)
{
    private readonly int match = Entry.Name.IndexOf(Typed, StringComparison.OrdinalIgnoreCase);

    /// <summary>Gets the name up to the part that was typed.</summary>
    public string Before => this.match < 0 ? this.Entry.Name : this.Entry.Name[..this.match];

    /// <summary>Gets the part of the name that was typed.</summary>
    public string Match => this.match < 0 ? string.Empty : this.Entry.Name.Substring(this.match, this.Typed.Length);

    /// <summary>Gets the name after the part that was typed.</summary>
    public string After => this.match < 0 ? string.Empty : this.Entry.Name[(this.match + this.Typed.Length)..];
}
