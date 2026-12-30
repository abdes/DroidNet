// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Values that represent a DockGroup orientation.
/// </summary>
public enum DockGroupOrientation
{
    /// <summary>
    /// When a group is empty or only has one slot occupied, its orientation can
    /// still become `Horizontal` or `Vertical`. So, it is `Undetermined` for
    /// now.
    /// </summary>
    Undetermined = 0,

    /// <summary>
    /// `Horizontal` orientation; can only add without expansion if the requested
    /// orientation is also `Horizontal`.
    /// </summary>
    Horizontal = 1,

    /// <summary>
    /// `Vertical` orientation; can only add without expansion if the requested
    /// orientation is also `Vertical`.
    /// </summary>
    Vertical = 2,
}
