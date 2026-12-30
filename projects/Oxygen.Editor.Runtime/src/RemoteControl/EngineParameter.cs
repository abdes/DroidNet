// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>What a command takes at one place of its line.</summary>
/// <param name="Name">The parameter's name.</param>
/// <param name="Help">What it is for.</param>
/// <param name="IsRequired">Whether the command needs it.</param>
/// <param name="Choices">The values it accepts, when these are a few.</param>
public sealed record EngineParameter(string Name, string Help, bool IsRequired, IReadOnlyList<string> Choices);
