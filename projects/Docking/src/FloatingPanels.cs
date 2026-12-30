// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// A floating dock in a <see cref="DockingLayout"/>.
/// </summary>
/// <param name="Panels">The identifiers of its panels, in the order of the tabs.</param>
/// <param name="Shown">The identifier of the panel that shows.</param>
/// <param name="Host">Where its host is, in the host's own words.</param>
public sealed record FloatingPanels(IReadOnlyList<string> Panels, string? Shown, string? Host);
