// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Aura.Controls;

/// <summary>
///     How much room the tabs of a <see cref="TabStrip"/> take.
/// </summary>
public enum TabSize
{
    /// <summary>
    ///     The size for the documents of a window: 32 pixels high, as the title bar they stand in.
    /// </summary>
    Standard,

    /// <summary>
    ///     The size for tabs that repeat many times in a window, such as those of tool panels: 26 pixels high, with
    ///     smaller text. A tab can become much narrower.
    /// </summary>
    Small,
}
