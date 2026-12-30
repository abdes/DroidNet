// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Indicates the origin of a layout change when the
/// <see cref="IDocker.LayoutChanged">corresponding event</see> is triggered
/// by the docker.
/// </summary>
public enum LayoutChangeReason
{
    /// <summary>
    /// Indicates that the layout change is only because of docks being resized,
    /// which does not require the existing layout to be rebuilt.
    /// </summary>
    Resize = 0,

    /// <summary>
    /// Indicates that the layout change is due to operations on docks that
    /// would require the layout to be rebuilt.
    /// </summary>
    Docking = 1,

    /// <summary>
    /// Indicates that another panel of a dock shows. The layout does not need to
    /// be rebuilt.
    /// </summary>
    Shown = 2,

    /// <summary>
    /// Indicates that a floating host is in another place or has another size.
    /// The layout does not need to be rebuilt.
    /// </summary>
    Placement = 3,
}
