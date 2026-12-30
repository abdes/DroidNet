// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Windows.Input;

namespace Oxygen.Editor.Console.Variables;

/// <summary>What the dialog says in the place of the variables, when it has none to show.</summary>
/// <param name="Title">What it is.</param>
/// <param name="Text">What to know about it; empty for nothing.</param>
/// <param name="ActionLabel">What the author can do about it; empty for nothing.</param>
/// <param name="Action">Does it.</param>
internal sealed record EngineVariablesNotice(string Title, string Text, string ActionLabel, ICommand? Action)
{
    /// <summary>Gets a value indicating whether there is more to know.</summary>
    public bool HasText => this.Text.Length > 0;

    /// <summary>Gets a value indicating whether the author can do something about it.</summary>
    public bool HasAction => this.Action is not null;
}
