// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Why a panel is not in its place.
/// </summary>
public enum PanelAbsence
{
    /// <summary>
    /// Another host than the main one shows it.
    /// </summary>
    Floating = 0,

    /// <summary>
    /// It is closed, and shown nowhere.
    /// </summary>
    Closed = 1,
}
