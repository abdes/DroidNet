// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Workspace;

/// <content>
/// The room that the segments take, which a layout engine needs before it draws them.
/// </content>
public partial class Docker
{
    /// <summary>
    /// The room between two docks, where the splitter is.
    /// </summary>
    internal const double Gap = 6;

    private static bool IsDrawn(IDock dock) => dock.State != DockingState.Minimized && dock is not Detail.Dock { IsAway: true };

    // Names in a tray take no room of the docks.
    private static bool HasDrawnDocks(DockingTreeNode? node)
        => node is not null && node.Value switch
        {
            TrayGroup => false,
            DockGroup group => group.Docks.Any(IsDrawn),
            _ => HasDrawnDocks(node.Left) || HasDrawnDocks(node.Right),
        };

    private static void MeasureSegments(DockingTreeNode node)
    {
        List<Width?> widths;
        List<Height?> heights;
        if (node.Value is DockGroup group)
        {
            var docks = group.Docks.Where(IsDrawn).ToList();
            widths = [.. docks.Select(dock => dock.Width)];
            heights = [.. docks.Select(dock => dock.Height)];
        }
        else
        {
            widths = [];
            heights = [];
            foreach (var child in new[] { node.Left, node.Right })
            {
                if (child is not null && HasDrawnDocks(child))
                {
                    MeasureSegments(child);
                    widths.Add(child.Value.MeasuredWidth);
                    heights.Add(child.Value.MeasuredHeight);
                }
            }
        }

        // Along its orientation a segment is as long as all of its parts, and across as long as one of them.
        var isVertical = node.Value.Orientation == DockGroupOrientation.Vertical;
        node.Value.MeasuredWidth = new Width(isVertical ? FirstOf(widths) : SumOf(widths));
        node.Value.MeasuredHeight = new Height(isVertical ? SumOf(heights) : FirstOf(heights));
    }

    private static string? FirstOf(IEnumerable<Length?> lengths)
        => lengths.FirstOrDefault(length => length is { IsNullOrEmpty: false })?.ToString();

    private static string? SumOf(IReadOnlyCollection<Length?> lengths)
    {
        var sum = Gap * (lengths.Count - 1);
        foreach (var length in lengths)
        {
            // Only pixels can be added.
            if (length is not { IsPixels: true })
            {
                return FirstOf(lengths);
            }

            sum += length.Number;
        }

        return lengths.Count == 0 ? null : sum.ToString(CultureInfo.InvariantCulture);
    }
}
