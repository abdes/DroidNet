// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Aura.Docking;

/// <summary>
/// Provides data for the <see cref="AuraDockingHost.WindowFailed"/> event.
/// </summary>
/// <param name="exception">Why there is no window.</param>
public sealed class WindowFailedEventArgs(Exception exception) : EventArgs
{
    /// <summary>
    /// Gets why there is no window.
    /// </summary>
    public Exception Exception { get; } = exception;
}
