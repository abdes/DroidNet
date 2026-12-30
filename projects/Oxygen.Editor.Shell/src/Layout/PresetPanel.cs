// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>The first place of a panel in a <see cref="WorkspacePreset"/>.</summary>
/// <param name="Id">The identity of the panel.</param>
/// <param name="Side">The side it stands at, or <see cref="AnchorPosition.With"/> to be among the tabs of <see cref="Of"/>.</param>
public sealed record PresetPanel(string Id, AnchorPosition Side)
{
    /// <summary>Gets the panel that the side is meant of, or <see langword="null"/> for a side of the window.</summary>
    public string? Of { get; init; }

    /// <summary>Gets the width, in device-independent pixels, or <see langword="null"/> for what is left.</summary>
    public double? Width { get; init; }

    /// <summary>Gets the height, in device-independent pixels, or <see langword="null"/> for what is left.</summary>
    public double? Height { get; init; }

    /// <summary>Gets a value indicating whether the panel is minimized.</summary>
    public bool Minimized { get; init; }
}
