// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Provides data for the <see cref="IDocker.LayoutChanged"/> event.
/// </summary>
/// <param name="reason">The reason for the layout change.</param>
public class LayoutChangedEventArgs(LayoutChangeReason reason) : EventArgs
{
    /// <summary>
    /// Gets the reason for the layout change.
    /// </summary>
    public LayoutChangeReason Reason => reason;
}
