// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Shell.Palette;

/// <summary>What a source knows of the word at the cursor.</summary>
/// <param name="Start">Where the word begins in the line.</param>
/// <param name="Length">How long it is.</param>
/// <param name="Typed">The part of the word before the cursor, which the rows show marked.</param>
/// <param name="Entries">What can take its place, the best first.</param>
/// <param name="Note">What there is to know while typing it, such as the present value; empty for nothing.</param>
public sealed record PaletteCompletion(int Start, int Length, string Typed, IReadOnlyList<PaletteEntry> Entries, string Note)
{
    /// <summary>Gets the completion of a word that the source does not know.</summary>
    public static PaletteCompletion None { get; } = new(0, 0, string.Empty, [], string.Empty);
}
