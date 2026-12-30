// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>How a command of a line ended.</summary>
public enum EngineReplyKind
{
    /// <summary>It worked.</summary>
    Done,

    /// <summary>It was called off.</summary>
    CalledOff,

    /// <summary>It failed.</summary>
    Failed,
}
