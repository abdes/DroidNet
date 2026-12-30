// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A command has set a variable of an engine.</summary>
/// <param name="variable">The variable, as the engine tells it now.</param>
public sealed class EngineVariableEventArgs(EngineVariable variable) : EventArgs
{
    /// <summary>Gets the variable, as the engine tells it now.</summary>
    public EngineVariable Variable { get; } = variable;
}
