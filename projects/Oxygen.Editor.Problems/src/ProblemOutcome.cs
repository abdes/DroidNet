// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;

namespace Oxygen.Editor.Problems;

/// <summary>What the last action on a problem did, or why it did nothing: the line under the list, shared by every row.</summary>
public sealed partial class ProblemOutcome : ObservableObject
{
    /// <summary>Gets the outcome as a sentence; empty before any action.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasText))]
    public partial string Text { get; private set; } = string.Empty;

    /// <summary>Gets a value indicating whether there is an outcome to show.</summary>
    public bool HasText => this.Text.Length != 0;

    /// <summary>Shows an outcome in place of the previous one.</summary>
    /// <param name="text">What happened, as a sentence.</param>
    public void Report(string text)
    {
        ArgumentNullException.ThrowIfNull(text);
        this.Text = text;
    }

    /// <summary>Removes the outcome, as when another action starts.</summary>
    public void Clear() => this.Text = string.Empty;
}
