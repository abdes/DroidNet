// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// A part of an edge in a <see cref="DockingLayout"/>. It is exactly one of three: a <see cref="Row"/>, a
/// <see cref="Column"/>, or a dock with <see cref="Panels"/>. Everything else belongs to a dock.
/// </summary>
public sealed record DockingPart
{
    /// <summary>
    /// Gets the parts that stand beside each other, from left to right.
    /// </summary>
    public IReadOnlyList<DockingPart>? Row { get; init; }

    /// <summary>
    /// Gets the parts that stand above each other, from top to bottom.
    /// </summary>
    public IReadOnlyList<DockingPart>? Column { get; init; }

    /// <summary>
    /// Gets the panels that have their place in the dock, in the order of the tabs.
    /// </summary>
    public IReadOnlyList<PanelPlace>? Panels { get; init; }

    /// <summary>
    /// Gets the identifier of the panel that shows, or <see langword="null"/> when all are away.
    /// </summary>
    public string? Shown { get; init; }

    /// <summary>
    /// Gets the width of the dock, or <see langword="null"/> when it is as wide as the room it stands in.
    /// </summary>
    public string? Width { get; init; }

    /// <summary>
    /// Gets the height of the dock, or <see langword="null"/> when it is as high as the room it stands in.
    /// </summary>
    public string? Height { get; init; }

    /// <summary>
    /// Gets a value indicating whether the dock is minimized.
    /// </summary>
    public bool Minimized { get; init; }

    /// <summary>
    /// Gets the places of all panels in this part.
    /// </summary>
    /// <returns>The places, from left to right and from top to bottom.</returns>
    internal IEnumerable<PanelPlace> GetPlaces() => this.Panels ?? (this.Row ?? this.Column!).SelectMany(part => part.GetPlaces());
}
