// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.Controls.Feedback;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>One row of the Problems panel: one cause, with every problem it explains, in words the user knows, and what
/// fixes it.</summary>
/// <remarks>Each kind of cause has a row of its own type, whose commands the view shows as the row's actions.</remarks>
public abstract partial class ProblemRow : ObservableObject
{
    private readonly IDesktopIntegration desktop;

    /// <summary>Initializes a new instance of the <see cref="ProblemRow"/> class.</summary>
    /// <param name="desktop">The clipboard the problem's details are copied to.</param>
    protected ProblemRow(IDesktopIntegration desktop)
    {
        ArgumentNullException.ThrowIfNull(desktop);
        this.desktop = desktop;
    }

    /// <summary>Gets the problems the row stands for; at least one, except while a repair of the last one ends.</summary>
    public abstract IReadOnlyList<AssetProblem> Problems { get; }

    /// <summary>Gets the most serious severity of the row's problems; a row whose repair ends without any left is a
    /// warning until it goes.</summary>
    public FindingSeverity Severity => this.Problems.Select(static problem => problem.Severity.ToFindingSeverity()).DefaultIfEmpty(FindingSeverity.Warning).Max();

    /// <summary>Gets what is wrong, as a sentence.</summary>
    public abstract string Message { get; }

    /// <summary>Gets where it is and what it means for the user.</summary>
    public abstract string Caption { get; }

    /// <summary>Gets what the row shows when it is expanded; null when there is nothing more to say.</summary>
    public virtual object? Details => null;

    /// <summary>Gets a value indicating whether the row's problems are being fixed.</summary>
    public virtual bool IsBusy => false;

    /// <summary>Gets how much is fixed while <see cref="IsBusy"/>, from 0 to 1.</summary>
    public virtual double Progress => 0;

    /// <summary>Gets or sets a value indicating whether the details show.</summary>
    [ObservableProperty]
    public partial bool IsExpanded { get; set; }

    /// <summary>Takes the problems the row's cause has now.</summary>
    /// <param name="problems">The problems.</param>
    /// <returns><see langword="false"/> when a new row must stand for them.</returns>
    public virtual bool TryUpdate(IReadOnlyList<AssetProblem> problems) => this.Problems.SequenceEqual(problems);

    /// <summary>Gets the name screen readers read for the row.</summary>
    /// <returns>The severity, the message and the caption.</returns>
    public override string ToString() => $"{this.Severity}: {this.Message}. {this.Caption}";

    [RelayCommand]
    private void CopyDetails() => this.desktop.CopyText(ProblemReport.Of(this.Problems));
}
