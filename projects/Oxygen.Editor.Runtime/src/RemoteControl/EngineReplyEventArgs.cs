// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A line has ended.</summary>
/// <param name="replies">What each of its commands has said; empty when they had nothing to tell.</param>
public sealed class EngineReplyEventArgs(IReadOnlyList<EngineReply> replies) : EventArgs
{
    /// <summary>Gets what each command of the line has said; empty when they had nothing to tell.</summary>
    public IReadOnlyList<EngineReply> Replies { get; } = replies;
}
