// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A program could not be reached through its remote control.</summary>
public sealed class RemoteControlException : Exception
{
    /// <summary>Initializes a new instance of the <see cref="RemoteControlException"/> class.</summary>
    public RemoteControlException()
    {
    }

    /// <summary>Initializes a new instance of the <see cref="RemoteControlException"/> class.</summary>
    /// <param name="message">What failed.</param>
    public RemoteControlException(string message)
        : base(message)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="RemoteControlException"/> class.</summary>
    /// <param name="message">What failed.</param>
    /// <param name="innerException">The cause.</param>
    public RemoteControlException(string message, Exception innerException)
        : base(message, innerException)
    {
    }
}
