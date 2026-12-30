// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Aura.Controls;

/// <summary>
///     What a <see cref="TabStrip"/> does with the tabs that have no room.
/// </summary>
public enum TabOverflow
{
    /// <summary>
    ///     The tabs scroll. An arrow at each end leads to those that are not seen.
    /// </summary>
    Scroll,

    /// <summary>
    ///     The tabs that have no room leave the row, and a button after the others lists them. It works together with
    ///     <see cref="TabWidthPolicy.Compact"/>: the selected tab shows its whole name, and the others get narrower only as
    ///     long as the beginning of their names can be read.
    /// </summary>
    List,
}
