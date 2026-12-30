// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A command of an engine failed, or the connection closed before it replied.</summary>
public sealed class EngineCommandException : Exception
{
    /// <summary>The code used when the connection closed before the reply.</summary>
    public const int ConnectionClosedCode = -1;

    /// <summary>Initializes a new instance of the <see cref="EngineCommandException"/> class.</summary>
    public EngineCommandException()
    {
    }

    /// <summary>Initializes a new instance of the <see cref="EngineCommandException"/> class.</summary>
    /// <param name="message">The failure.</param>
    public EngineCommandException(string message)
        : base(message)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="EngineCommandException"/> class.</summary>
    /// <param name="message">The failure.</param>
    /// <param name="innerException">The cause.</param>
    public EngineCommandException(string message, Exception innerException)
        : base(message, innerException)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="EngineCommandException"/> class.</summary>
    /// <param name="code">The JSON-RPC error code.</param>
    /// <param name="message">The failure the command reported.</param>
    /// <param name="data">The command's error data, such as its output and scene issues.</param>
    public EngineCommandException(int code, string message, JsonNode? data)
        : base(message)
    {
        this.Code = code;
        this.ErrorData = data;
    }

    /// <summary>Gets the JSON-RPC error code.</summary>
    public int Code { get; }

    /// <summary>Gets the command's error data.</summary>
    public JsonNode? ErrorData { get; }
}
