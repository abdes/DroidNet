// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;

namespace DroidNet.Docking.Workspace;

/// <content>
/// Docking tree optimization.
/// </content>
public partial class Docker
{
    private bool isConsolidating;

    private static DockingTreeNode? CheckCollapsibleLeafNode(DockingTreeNode node)
    {
        if (!node.IsLeaf)
        {
            return null;
        }

        if (node is { Value: DockGroup { Docks.Count: 0 }, Parent: { } parent })
        {
            parent.RemoveChild(node);
            return parent;
        }

        // Potential for collapsing into parent or merger with sibling
        return node.Sibling is null or { IsLeaf: true } ? node.Parent : null;
    }

    private static DockingTreeNode? SimplifyChildren(DockingTreeNode node)
    {
        var orientation = node.Value.Orientation;
        if (node is { Left: { } left, Right: { } right })
        {
            // Two leaf children with compatible orientations => merge the children
            if (left.IsLeaf && right.IsLeaf && Fits(left) && Fits(right))
            {
                node.MergeLeafParts();
                return node;
            }

            return null;
        }

        if ((node.Left ?? node.Right) is not { } child)
        {
            return node.Parent;
        }

        // Single child with compatible orientation => assimilate child into parent, unless it is the center group node.
        if (child.Value is CenterGroup || (orientation != DockGroupOrientation.Undetermined && !Fits(child)))
        {
            return null;
        }

        node.AssimilateChild(child);
        return node;

        bool Fits(DockingTreeNode part)
            => part.Value.Orientation == DockGroupOrientation.Undetermined || part.Value.Orientation == orientation;
    }

    /// <summary>
    /// Consolidates the docking tree upwards starting from the specified segment.
    /// </summary>
    /// <param name="startingSegment">The layout segment from which to start the consolidation.</param>
    private void ConsolidateUp(LayoutSegment? startingSegment)
    {
        // Manipulations of the docking tree during a consolidation may ask for another one. The ongoing one does it all.
        if (startingSegment is null || this.isConsolidating)
        {
            return;
        }

        this.isConsolidating = true;
        try
        {
            var node = this.FindNode(startingSegment);
            Debug.Assert(
                node is not null,
                $"request to start consolidation with a segment that is not in a node: {startingSegment}");
            while (node is not null)
            {
                node = this.ConsolidateIfNeeded(node);
            }
        }
        finally
        {
            this.isConsolidating = false;
        }
    }

    // An edge that has only its tray left goes away.
    private DockingTreeNode? RemoveEmptyEdge(DockingTreeNode node)
    {
        if (node is not { Value: EdgeGroup, Left: null, Right.Value: TrayGroup } and not { Value: EdgeGroup, Right: null, Left.Value: TrayGroup })
        {
            return null;
        }

        _ = this.edges.Remove(this.edges.First(entry => entry.Value == node.Value).Key);

        Debug.Assert(node.Parent is not null, $"unexpected edge node {node} without a parent");
        var parent = node.Parent;
        parent.RemoveChild(node);
        return parent;
    }

    private DockingTreeNode? ConsolidateIfNeeded(DockingTreeNode node)
    {
        // Center group cannot be optimized.
        if (node.Value is CenterGroup)
        {
            return null;
        }

        // Chain call optimization until one of them returns the next node to be optimized.
        return this.RemoveEmptyEdge(node)
               ?? CheckCollapsibleLeafNode(node)
               ?? SimplifyChildren(node);
    }
}
