// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>A problem the user fixes at a place: a line of a file, or a node of a scene.</summary>
/// <remarks>The row offers the places its creator can lead to; a problem that names neither only says what is wrong.</remarks>
public sealed partial class LocatedProblemRow : ProblemRow
{
    private readonly AssetProblem problem;
    private readonly ProblemOutcome outcome;
    private readonly Func<Task>? open;
    private readonly Func<Task<bool>>? showInScene;

    /// <summary>Initializes a new instance of the <see cref="LocatedProblemRow"/> class.</summary>
    /// <param name="problem">The problem.</param>
    /// <param name="open">Opens the file at the problem, and says itself when it cannot; null when there is no file to
    /// open.</param>
    /// <param name="showInScene">Shows the node in its scene, and tells whether it did; null when the problem names none.</param>
    /// <param name="outcome">Where the row says that the place is gone.</param>
    /// <param name="desktop">The clipboard.</param>
    public LocatedProblemRow(AssetProblem problem, Func<Task>? open, Func<Task<bool>>? showInScene, ProblemOutcome outcome, IDesktopIntegration desktop)
        : base(desktop)
    {
        ArgumentNullException.ThrowIfNull(problem);
        ArgumentNullException.ThrowIfNull(outcome);
        this.problem = problem;
        this.open = open;
        this.showInScene = showInScene;
        this.outcome = outcome;
        this.Problems = [problem];
        this.Details = ProblemDiagnostic.Of(problem);
    }

    /// <inheritdoc/>
    public override IReadOnlyList<AssetProblem> Problems { get; }

    /// <inheritdoc/>
    /// <remarks>The message is its producer's, word for word.</remarks>
    public override string Message => this.problem.Message;

    /// <inheritdoc/>
    public override string Caption => this.problem.File is not { } file ? "While the scene was running"
        : this.problem.Line is { } line ? string.Create(CultureInfo.CurrentCulture, $"{Path.GetFileName(file)}, line {line}")
        : this.CanOpen ? Path.GetFileName(file)
        : RelocationPaths.GetDisplayName(Path.GetFileName(file));

    /// <inheritdoc/>
    public override object? Details { get; }

    /// <summary>Gets a value indicating whether the row offers to open the file.</summary>
    public bool CanOpen => this.open is not null;

    /// <summary>Gets a value indicating whether the row offers to show the node.</summary>
    public bool CanShowInScene => this.showInScene is not null;

    [RelayCommand(CanExecute = nameof(CanOpen))]
    private Task OpenAsync() => this.open!();

    [RelayCommand(CanExecute = nameof(CanShowInScene))]
    private async Task ShowInSceneAsync()
    {
        this.outcome.Clear();
        if (!await this.showInScene!().ConfigureAwait(true))
        {
            this.outcome.Report("The node is no longer in a scene that can be shown.");
        }
    }
}
