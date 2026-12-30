// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A command of an engine.</summary>
/// <param name="Name">The name.</param>
/// <param name="Help">What it does, and why it cannot run now, if it cannot.</param>
public sealed record EngineCommand(string Name, string Help);
