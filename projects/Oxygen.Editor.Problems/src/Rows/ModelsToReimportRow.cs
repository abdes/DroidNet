// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using System.Collections.ObjectModel;
using System.Globalization;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Controls.Feedback;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>The models that need to be imported again, because their import record cannot be read or their last reimport
/// failed: one command repairs them all.</summary>
/// <remarks>
/// There is one such row. It stays the same object while models come and go, and shows how far it is while it repairs them;
/// a model leaves it when its problems do.
/// </remarks>
public sealed partial class ModelsToReimportRow : ProblemRow
{
    private const int NamedModels = 3;

    private readonly ModelRepairs repairs;
    private readonly ProblemOutcome outcome;
    private ImmutableArray<AssetProblem> problems = [];
    private Run? run;

    /// <summary>Initializes a new instance of the <see cref="ModelsToReimportRow"/> class.</summary>
    /// <param name="problems">The problems of the models.</param>
    /// <param name="repairs">Imports the models.</param>
    /// <param name="outcome">Where the row says how many models it repaired.</param>
    /// <param name="desktop">The clipboard.</param>
    public ModelsToReimportRow(IReadOnlyList<AssetProblem> problems, ModelRepairs repairs, ProblemOutcome outcome, IDesktopIntegration desktop)
        : base(desktop)
    {
        ArgumentNullException.ThrowIfNull(repairs);
        ArgumentNullException.ThrowIfNull(outcome);
        this.repairs = repairs;
        this.outcome = outcome;
        _ = this.TryUpdate(problems);
    }

    /// <inheritdoc/>
    public override IReadOnlyList<AssetProblem> Problems => this.problems;

    /// <summary>Gets the models, by name.</summary>
    public ObservableCollection<ModelToReimport> Models { get; } = [];

    /// <inheritdoc/>
    public override string Message
    {
        get
        {
            if (this.run is { } current)
            {
                return current.Total == 1 ? $"Reimporting {current.Name}" : string.Create(CultureInfo.CurrentCulture, $"Reimporting {current.Total} models");
            }

            if (this.HaveAllFailed)
            {
                return $"{this.Names} could not be reimported";
            }

            return this.Models.Count == 1
                ? $"{this.Names} needs to be imported again"
                : string.Create(CultureInfo.CurrentCulture, $"{this.Models.Count} models need to be imported again");
        }
    }

    /// <inheritdoc/>
    public override string Caption
    {
        get
        {
            if (this.run is { } current)
            {
                return current.Total == 1 ? "The Cooking panel shows its output." : string.Create(CultureInfo.CurrentCulture, $"{current.Name}, {current.Done + 1} of {current.Total}");
            }

            if (this.Models.Count == 1)
            {
                return this.HaveAllFailed ? this.Models[0].Caption : $"{this.Models[0].Caption} {this.WhatIsKept}";
            }

            return this.HaveAllFailed ? "Expand to see why." : $"{this.Names}. Their import data is out of date. {this.WhatIsKept}";
        }
    }

    /// <inheritdoc/>
    public override object? Details => this.Models.Count > 1 ? this : null;

    /// <inheritdoc/>
    public override bool IsBusy => this.run is not null;

    /// <inheritdoc/>
    public override double Progress => this.run is { } current ? (current.Done + 0.5) / current.Total : 0;

    /// <summary>Gets what the command says.</summary>
    public string ReimportLabel => this.HaveAllFailed ? "Try again" : this.Models.Count == 1 ? "Reimport" : "Reimport all";

    private bool HaveAllFailed => this.Models.Count != 0 && this.Models.All(static model => model.HasFailed);

    private string Names => FindingItems.Summarize([.. this.Models.Select(static model => model.Name)], NamedModels);

    private string WhatIsKept => this.Models.All(static model => model.KeepsSettings)
        ? "Your import settings are kept."
        : "The settings that cannot be read return to their defaults.";

    /// <summary>Tells whether a problem is one of a model that importing again repairs.</summary>
    /// <param name="problem">The problem.</param>
    /// <returns>Whether the row stands for it.</returns>
    public static bool IsFor(AssetProblem problem)
        => problem is ModelReimportFailedProblem or UnreadableModelRecordProblem { Record.Recovered: not null };

    /// <inheritdoc/>
    public override bool TryUpdate(IReadOnlyList<AssetProblem> problems)
    {
        ArgumentNullException.ThrowIfNull(problems);
        this.problems = [.. problems];
        var unreadable = problems.OfType<UnreadableModelRecordProblem>().ToDictionary(static problem => problem.Model);
        var failed = problems.OfType<ModelReimportFailedProblem>().ToDictionary(static problem => problem.Model);
        var identities = unreadable.Keys.Union(failed.Keys).OrderBy(static model => model.Name, StringComparer.OrdinalIgnoreCase).ThenBy(static model => model).ToList();
        foreach (var gone in this.Models.Where(model => !identities.Contains(model.Model)).ToList())
        {
            _ = this.Models.Remove(gone);
        }

        for (var index = 0; index < identities.Count; index++)
        {
            if (index == this.Models.Count || this.Models[index].Model != identities[index])
            {
                this.Models.Insert(index, new(identities[index], model => this.ReimportAsync([model]), this.ShowAsync));
            }

            this.Models[index].Update(unreadable.GetValueOrDefault(identities[index]), failed.GetValueOrDefault(identities[index]));
        }

        this.OnPropertyChanged(string.Empty);
        return true;
    }

    private bool CanReimport() => !this.IsBusy;

    [RelayCommand(CanExecute = nameof(CanReimport))]
    private Task ReimportAllAsync() => this.ReimportAsync([.. this.Models]);

    // Each model is a run of its own in the Cooking panel; one that fails does not stop the others.
    private async Task ReimportAsync(IReadOnlyList<ModelToReimport> models)
    {
        if (this.IsBusy || models.Count == 0)
        {
            return;
        }

        this.outcome.Clear();
        var failures = 0;
        var done = 0;
        try
        {
            foreach (var model in models)
            {
                this.Show(new(model.Name, done, models.Count));
                failures += await this.repairs.ReimportAsync(model.Model).ConfigureAwait(true) is null ? 0 : 1;
                done++;
            }
        }
        catch (OperationCanceledException)
        {
            // The rest stays listed; the outcome says how many were done.
        }

        this.outcome.Report(models.Count == 1 && failures == 0 && done == 1
            ? $"{models[0].Name} was reimported."
            : string.Create(CultureInfo.CurrentCulture, $"{done - failures} of {models.Count} models reimported."));
        this.Show(progress: null);
    }

    private async Task ShowAsync(ModelToReimport model)
    {
        this.outcome.Clear();
        if (!await this.repairs.ShowAsync(model.Model).ConfigureAwait(true))
        {
            this.outcome.Report($"{model.Name} is not shown in the Content Explorer.");
        }
    }

    private void Show(Run? progress)
    {
        this.run = progress;
        this.OnPropertyChanged(string.Empty);
        this.ReimportAllCommand.NotifyCanExecuteChanged();
    }

    // The model being imported, and how many of how many are done.
    private sealed record Run(string Name, int Done, int Total);
}
