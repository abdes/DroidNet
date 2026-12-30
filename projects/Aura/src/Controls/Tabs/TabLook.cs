// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Aura.Controls;

/// <summary>
///     What the tabs of a <see cref="TabStrip"/> look like.
/// </summary>
public enum TabLook
{
    /// <summary>
    ///     Each tab has a background of its own, which tells the selected one and the one under the mouse. There is room
    ///     between the tabs.
    /// </summary>
    Filled,

    /// <summary>
    ///     Only the names and icons, side by side. What the strip belongs to draws the shape of the selected tab, at
    ///     <see cref="TabStrip.SelectedTabBounds"/>. The selected name stands out while the strip is in use.
    /// </summary>
    Plain,
}
