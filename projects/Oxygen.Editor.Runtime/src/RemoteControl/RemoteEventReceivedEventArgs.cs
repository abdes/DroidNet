// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>An event that a program published to a subscribed topic.</summary>
/// <param name="received">The event.</param>
public sealed class RemoteEventReceivedEventArgs(RemoteEvent received) : EventArgs
{
    /// <summary>Gets the event.</summary>
    public RemoteEvent Event { get; } = received;
}
