// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Values that represent the anchor position of a dockable view.
/// </summary>
public enum AnchorPosition
{
    /// <summary>Dock on the left side of the anchor.</summary>
    Left = 0,

    /// <summary>Dock at the top of the anchor.</summary>
    Top = 1,

    /// <summary>Dock on the right side of the anchor.</summary>
    Right = 2,

    /// <summary>Dock at the bottom of the anchor.</summary>
    Bottom = 3,

    /// <summary>Dock together with the anchor.</summary>
    With = 4,

    /// <summary>Add to the center dock.</summary>
    Center = 5,
}
