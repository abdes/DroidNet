// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Provides data for the <see cref="IDockingHost.DragEnded"/> event.
/// </summary>
/// <param name="end">Where the panel is now.</param>
public sealed class DragEndedEventArgs(DragEnd end) : EventArgs
{
    /// <summary>
    /// Gets where the panel is now.
    /// </summary>
    public DragEnd End { get; } = end;

    /// <summary>
    /// Gets or sets a value indicating whether the docker accepted it. When it did not, nothing has changed, and the host shows
    /// again what its docks say.
    /// </summary>
    public bool Accepted { get; set; }
}
