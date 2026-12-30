// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A command that has run.</summary>
/// <param name="Name">The command's name, such as <c>cvar.set</c>.</param>
/// <param name="Arguments">Its arguments, by the names of its parameters.</param>
public sealed record RanCommand(string Name, JsonObject Arguments);
