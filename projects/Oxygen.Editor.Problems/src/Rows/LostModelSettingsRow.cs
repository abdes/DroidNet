// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>A model whose import settings are lost: the user chooses them again to import it.</summary>
public sealed partial class LostModelSettingsRow : ProblemRow
{
    private readonly UnreadableModelRecordProblem problem;
    private readonly ModelRepairs repairs;
    private readonly ProblemOutcome outcome;

    /// <summary>Initializes a new instance of the <see cref="LostModelSettingsRow"/> class.</summary>
    /// <param name="problem">The model's problem.</param>
    /// <param name="repairs">Asks for the settings and imports the model.</param>
    /// <param name="outcome">Where a failure is said.</param>
    /// <param name="desktop">The clipboard.</param>
    public LostModelSettingsRow(UnreadableModelRecordProblem problem, ModelRepairs repairs, ProblemOutcome outcome, IDesktopIntegration desktop)
        : base(desktop)
    {
        ArgumentNullException.ThrowIfNull(problem);
        this.problem = problem;
        this.repairs = repairs;
        this.outcome = outcome;
        this.Problems = [problem];
    }

    /// <inheritdoc/>
    public override IReadOnlyList<AssetProblem> Problems { get; }

    /// <inheritdoc/>
    public override string Message => $"The import settings of {this.problem.Model.Name} cannot be read";

    /// <inheritdoc/>
    public override string Caption => this.CanChooseSettings ? $"{this.problem.Record.Reason} Choose them again to import the model." : this.problem.Record.Reason;

    /// <summary>Gets a value indicating whether new settings may replace the lost ones; a file that only could not be opened
    /// may still hold them.</summary>
    public bool CanChooseSettings => !this.problem.Record.IsInaccessible;

    [RelayCommand(CanExecute = nameof(CanChooseSettings))]
    private async Task ChooseSettingsAsync()
    {
        this.outcome.Clear();
        try
        {
            if (await this.repairs.ChooseSettingsAsync(this.problem.Model).ConfigureAwait(true) is { } failure)
            {
                this.outcome.Report($"{this.problem.Model.Name} was not imported. {failure}");
            }
        }
        catch (OperationCanceledException)
        {
            // The Cooking panel keeps the cancelled run.
        }
    }
}
