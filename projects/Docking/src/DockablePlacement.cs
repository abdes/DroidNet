// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Indicates how new views, added to a <see cref="IDock" /> should be
/// positioned inside the dock.
/// </summary>
public enum DockablePlacement
{
    /// <summary>
    /// Insert the new dockable at the first position in the dock.
    /// </summary>
    First = 0,

    /// <summary>
    /// Insert the new dockable at the last position in the dock.
    /// </summary>
    Last = 1,

    /// <summary>
    /// Insert the new dockable after the currently active item in the dock. If
    /// no item is currently active, behave similarly to <see cref="First" />.
    /// </summary>
    AfterActiveItem = 2,

    /// <summary>
    /// Insert the new dockable before the currently active item in the dock. If
    /// no item is currently active, behave similarly to <see cref="First" />.
    /// </summary>
    BeforeActiveItem = 3,
}
