// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// An edge of a <see cref="DockingLayout"/>.
/// </summary>
/// <param name="Side">The side of the document: left, right, top or bottom.</param>
/// <param name="Content">What stands on the edge.</param>
public sealed record DockingEdge(AnchorPosition Side, DockingPart Content);
