// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Console.Variables;

/// <summary>The variables of a section whose names share the parts after the domain, such as those of the local fog.</summary>
/// <param name="heading">The shared parts, in words; empty for the variables that have none.</param>
/// <param name="cards">The variables.</param>
internal sealed class EngineVariableGroup(string heading, IReadOnlyList<EngineVariableCard> cards)
{
    /// <summary>Gets the shared parts, in words; empty for the variables that have none.</summary>
    public string Heading { get; } = heading;

    /// <summary>Gets the variables.</summary>
    public IReadOnlyList<EngineVariableCard> Cards { get; } = cards;

    /// <summary>Tells whether another group shows the same.</summary>
    /// <param name="other">The other group.</param>
    /// <returns><see langword="true"/> when heading and variables are the same.</returns>
    public bool ShowsTheSameAs(EngineVariableGroup other)
        => string.Equals(this.Heading, other.Heading, StringComparison.Ordinal) && this.Cards.SequenceEqual(other.Cards);
}
