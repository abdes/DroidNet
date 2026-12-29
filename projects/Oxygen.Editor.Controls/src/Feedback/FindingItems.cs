// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;

namespace Oxygen.Editor.Controls.Feedback;

/// <summary>Names the items a finding is about in one line.</summary>
public static class FindingItems
{
    /// <summary>Gets the line: every item when there are few, else the first ones and how many more there are.</summary>
    /// <param name="items">The items' names.</param>
    /// <param name="shown">How many items the line names; at least one.</param>
    /// <returns>The line, such as "Bun, Cheese, Sauce and 2 more"; empty without items.</returns>
    public static string Summarize(IReadOnlyList<string> items, int shown)
    {
        ArgumentNullException.ThrowIfNull(items);
        var named = Math.Max(1, shown);
        return items.Count switch
        {
            0 => string.Empty,
            1 => items[0],
            _ when items.Count <= named => string.Join(", ", items.Take(items.Count - 1)) + " and " + items[^1],
            _ => string.Join(", ", items.Take(named)) + string.Create(CultureInfo.CurrentCulture, $" and {items.Count - named} more"),
        };
    }
}
