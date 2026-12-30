// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A line goes to an engine.</summary>
/// <param name="line">The line, as it was typed.</param>
public sealed class EngineLineEventArgs(string line) : EventArgs
{
    /// <summary>Gets the line, as it was typed.</summary>
    public string Line { get; } = line;
}
