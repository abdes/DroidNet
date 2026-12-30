// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;

namespace DroidNet.Controls;

/// <summary>The decimal number that people read when a <see cref="double"/> is shown.</summary>
internal static class ShownDecimal
{
    /// <summary>Gets a value to the 15 significant digits that a double always holds: 0.1 × 0.1 is 0.01, and not
    /// 0.010000000000000002.</summary>
    /// <remarks>A cast keeps every digit of the nearest double instead, such as 1.23449999999999993 for 1.2345.</remarks>
    /// <param name="value">A finite value in the range of a decimal.</param>
    /// <returns>The decimal.</returns>
    public static decimal Of(double value)
        => decimal.Parse(value.ToString("G15", CultureInfo.InvariantCulture), NumberStyles.Float, CultureInfo.InvariantCulture);
}
