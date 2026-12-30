// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>What was said to a line, in the engine's words.</summary>
/// <param name="Text">The text.</param>
/// <param name="Kind">How it ended.</param>
public sealed record EngineReply(string Text, EngineReplyKind Kind)
{
    /// <summary>Gets everything that the answer holds beside its text, as JSON; empty when there is nothing.</summary>
    public string Data { get; init; } = string.Empty;
}
