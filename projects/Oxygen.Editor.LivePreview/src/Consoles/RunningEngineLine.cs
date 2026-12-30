// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.LivePreview.Consoles;

/// <summary>A line that runs in one of the session's engines.</summary>
/// <param name="Running">The line, which can be called off.</param>
/// <param name="Target">The engine it runs in.</param>
/// <remarks>
/// XAML binds to this type, and its compiler generates a setter for a property that has an init accessor: the properties
/// have none.
/// </remarks>
public sealed record RunningEngineLine(RunningLine Running, EngineTarget Target)
{
    /// <summary>Gets the line, which can be called off.</summary>
    public RunningLine Running { get; } = Running;

    /// <summary>Gets the engine the line runs in.</summary>
    public EngineTarget Target { get; } = Target;
}
