// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>What an engine answered to a command.</summary>
/// <param name="Result">The result of a command that worked, if it has one.</param>
/// <param name="Error">Why the command failed, or <see langword="null"/> when it worked.</param>
public sealed record EngineAnswer(JsonNode? Result, EngineError? Error)
{
    /// <summary>Gets the values of the command: those of its result, or those that came with its error.</summary>
    public JsonNode? Data => this.Error is { } error ? error.Data : (this.Result as JsonObject)?["data"];
}
