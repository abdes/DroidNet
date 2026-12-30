// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.LivePreview.Consoles;

/// <summary>A line that was typed for an engine, or what the engine has said to it.</summary>
/// <param name="target">The engine.</param>
/// <param name="level">How it ended; information for the line itself.</param>
/// <param name="text">The line as it was typed, or the engine's words.</param>
/// <param name="isTyped">Whether it is the line.</param>
public sealed class EngineLineLogEventArgs(EngineTarget target, LogLevel level, string text, bool isTyped) : EventArgs
{
    /// <summary>Gets the engine.</summary>
    public EngineTarget Target { get; } = target;

    /// <summary>Gets how it ended; information for the line itself.</summary>
    public LogLevel Level { get; } = level;

    /// <summary>Gets the line as it was typed, or the engine's words.</summary>
    public string Text { get; } = text;

    /// <summary>Gets a value indicating whether it is the line, and not an answer.</summary>
    public bool IsTyped { get; } = isTyped;

    /// <summary>Gets everything that the answer holds beside its text, as JSON; empty when there is nothing.</summary>
    public string Data { get; init; } = string.Empty;
}
