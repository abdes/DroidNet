// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>Represents an anchor point on the bottom side of a dockable object or workspace.</summary>
/// <param name="relativeTo">The dockable object to which this anchor is relative.</param>
public partial class AnchorBottom(IDockable? relativeTo = null) : Anchor(AnchorPosition.Bottom, relativeTo);
