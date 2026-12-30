// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Where a panel is after its tab was dragged.
/// </summary>
/// <param name="Panel">The panel whose tab was dragged.</param>
/// <param name="Host">The host it is in now.</param>
/// <param name="Dock">
/// The dock of that host whose tabs it was dropped on, or <see langword="null"/> when the host was made for the drag.
/// </param>
/// <param name="Position">
/// The position it has afterwards among the tabs of the dock, or -1 to be the last.
/// </param>
public sealed record DragEnd(IDockable Panel, IDockingHost Host, IDock? Dock = null, int Position = -1);
