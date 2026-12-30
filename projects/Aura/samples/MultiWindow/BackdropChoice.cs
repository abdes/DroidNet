// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Aura.Decoration;

namespace DroidNet.Samples.Aura.MultiWindow;

/// <summary>
///     A backdrop that the user can choose for every window of the sample.
/// </summary>
/// <param name="Name">What the user reads.</param>
/// <param name="Backdrop">The backdrop, or <see langword="null"/> for that of the category of each window.</param>
[SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "The sample's view models take it")]
public sealed record BackdropChoice(string Name, BackdropKind? Backdrop)
{
    /// <summary>Gets the name, which a screen reader reads for a choice in a list.</summary>
    /// <returns>The name.</returns>
    public override string ToString() => this.Name;
}
