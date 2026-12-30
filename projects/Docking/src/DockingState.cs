// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>Describes the docking state of a dockable view.</summary>
public enum DockingState
{
    /// <summary>
    /// The dockable has just been created or closed, and is currently not
    /// docked.
    /// </summary>
    Undocked = 0,

    /// <summary>
    /// The dockable is minimized and should not be presented. It may still be
    /// interacted with (not in its full form), to show it again or close it.
    /// </summary>
    Minimized = 1,

    /// <summary>
    /// The dockable is presented and will always be until it is closed or
    /// minimized.
    /// </summary>
    Pinned = 2,

    /// <summary>
    /// The dock is shown by another host than the main one. Its panels keep their
    /// places in the arrangement.
    /// </summary>
    Floating = 3,
}
