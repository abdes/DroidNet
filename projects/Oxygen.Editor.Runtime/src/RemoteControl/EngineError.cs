// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>Why a command failed, in the engine's words.</summary>
/// <param name="Code">The number of the error, which says how it failed.</param>
/// <param name="Message">The message a person would get.</param>
/// <param name="Data">What the command has to say besides, if anything.</param>
public sealed record EngineError(int Code, string Message, JsonNode? Data)
{
    /// <summary>The number of the error of a command that was called off.</summary>
    public const int CalledOffCode = -32003;
}
