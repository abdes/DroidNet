// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// The place of a panel in a <see cref="DockingLayout"/>.
/// </summary>
/// <param name="Id">The identifier of the panel.</param>
/// <param name="Away">Why the panel is not in its place, or <see langword="null"/> when it is.</param>
public sealed record PanelPlace(string Id, PanelAbsence? Away = null);
