// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// Represents an exception that is thrown when the creation of an instance of a docker-created type, such as dockables and docks, fails.
/// </summary>
public sealed class ObjectCreationException : Exception
{
    /// <summary>
    /// Initializes a new instance of the <see cref="ObjectCreationException"/> class.
    /// </summary>
    public ObjectCreationException()
        : this("could not create an instance of an object")
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="ObjectCreationException"/> class.
    /// </summary>
    /// <param name="message">What went wrong.</param>
    public ObjectCreationException(string? message)
        : base(message)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="ObjectCreationException"/> class.
    /// </summary>
    /// <param name="message">What went wrong.</param>
    /// <param name="innerException">The exception that is the cause of this one, if there is one.</param>
    public ObjectCreationException(string? message, Exception? innerException)
        : base(message, innerException)
    {
    }

    /// <summary>
    /// Gets the type of the object which creation failed.
    /// </summary>
    public required Type ObjectType { get; init; }

    /// <inheritdoc/>
    public override string Message => $"{base.Message} (ObjectType={this.ObjectType})";
}
