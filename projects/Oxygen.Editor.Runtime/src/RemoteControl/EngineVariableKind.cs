// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>What the value of an engine variable is.</summary>
public enum EngineVariableKind
{
    /// <summary>On or off.</summary>
    OnOff,

    /// <summary>A whole number.</summary>
    WholeNumber,

    /// <summary>A number.</summary>
    Number,

    /// <summary>A text.</summary>
    Text,
}
