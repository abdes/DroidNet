// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;
using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Layouts.GridFlow;

/// <summary>
/// Converts the lengths of docks to those of WinUI's grids.
/// </summary>
internal static class LengthExtensions
{
    /// <summary>
    /// Converts a length to a <see cref="GridLength"/>.
    /// </summary>
    /// <param name="length">The length.</param>
    /// <returns>The same length for a grid. One without a value takes a share of the available space.</returns>
    public static GridLength ToGridLength(this Length length)
        => length.IsNullOrEmpty
            ? new GridLength(1, GridUnitType.Star)
            : length.IsAuto
                ? GridLength.Auto
                : new GridLength(length.Number, length.IsStar ? GridUnitType.Star : GridUnitType.Pixel);
}
