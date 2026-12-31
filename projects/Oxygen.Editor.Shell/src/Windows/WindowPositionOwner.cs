// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Shell.Windows;

/// <summary>For whom the position of a kind of window is kept.</summary>
public enum WindowPositionOwner
{
    /// <summary>For nobody. Whoever opens the window says where it is.</summary>
    Nobody,

    /// <summary>For the user, whatever project is open.</summary>
    User,

    /// <summary>For each project.</summary>
    Project,
}
