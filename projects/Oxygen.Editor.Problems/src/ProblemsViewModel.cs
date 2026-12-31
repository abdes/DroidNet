// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Routing;
using Oxygen.Editor.Controls.Feedback;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Scripting;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems;

/// <summary>
/// The Problems panel: the problems of every asset family of the project and of the running scene, one row for each cause,
/// the most serious first.
/// </summary>
/// <remarks>
/// Problems update as files are saved, without taking focus; the tab title carries the error and warning counts. A
/// family's problem clears when its file is fixed or deleted; a runtime problem clears when the next session starts.
/// Each source raises its changes on the UI thread, where the panel subscribes. What a row says and does is the row's
/// (<see cref="ProblemRow"/>); the panel decides which rows show. Whether errors and warnings are listed is the user's, in
/// every project; the filter of one file ends with the session.
/// </remarks>
[RetainedViewModel]
public sealed partial class ProblemsViewModel : ObservableObject, IDisposable
{
    /// <summary>The panel name without counts.</summary>
    public const string BaseTitle = "Problems";

    /// <summary>The application-wide identity of the filters in the editor database.</summary>
    internal static readonly SettingKey<Filters> Key = new("Problems", "Filters");

    private readonly IReadOnlyList<IAssetProblemSource> sources;
    private readonly ProblemRows rows;
    private readonly IProjectSession session;
    private readonly IScripts? scripts;
    private readonly KeptState<Filters> kept;
    private bool isShowingKept;

    /// <summary>Initializes a new instance of the <see cref="ProblemsViewModel"/> class.</summary>
    /// <param name="sources">The session's problem sources: the family facts, and the running scene's problems.</param>
    /// <param name="rows">The rows of the problems.</param>
    /// <param name="outcome">What the rows' last action did.</param>
    /// <param name="session">The project session the panel lives in.</param>
    /// <param name="states">Keeps the filters from one start to the next.</param>
    public ProblemsViewModel(IAssetProblemSources sources, ProblemRows rows, ProblemOutcome outcome, IProjectSession session, KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(sources);
        ArgumentNullException.ThrowIfNull(rows);
        ArgumentNullException.ThrowIfNull(outcome);
        ArgumentNullException.ThrowIfNull(session);
        ArgumentNullException.ThrowIfNull(states);
        this.sources = sources.Sources;
        this.rows = rows;
        this.Outcome = outcome;
        this.session = session;
        this.scripts = this.sources.OfType<IScripts>().FirstOrDefault();
        foreach (var source in this.sources)
        {
            source.ProblemsChanged += this.OnProblemsChanged;
        }

        this.Refresh();
        this.kept = states.ForUser(Key);
        this.Loading = this.LoadAsync();
    }

    /// <summary>Gets the rows the filters let through.</summary>
    public ObservableCollection<ProblemRow> Rows { get; } = [];

    /// <summary>Gets what the rows' last action did.</summary>
    public ProblemOutcome Outcome { get; }

    /// <summary>Gets the row another part last asked to see, which the view brings into view; null when it is gone.</summary>
    [ObservableProperty]
    public partial ProblemRow? Requested { get; private set; }

    /// <summary>Gets or sets a value indicating whether errors are listed.</summary>
    [ObservableProperty]
    public partial bool ShowsErrors { get; set; } = true;

    /// <summary>Gets or sets a value indicating whether warnings are listed.</summary>
    [ObservableProperty]
    public partial bool ShowsWarnings { get; set; } = true;

    /// <summary>Gets the number of causes that are errors, whatever the filters let through.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Title), nameof(ErrorsLabel), nameof(HasErrors))]
    public partial int ErrorCount { get; private set; }

    /// <summary>Gets the number of causes that are warnings, whatever the filters let through.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Title), nameof(WarningsLabel), nameof(HasWarnings))]
    public partial int WarningCount { get; private set; }

    /// <summary>Gets a value indicating whether every script is being checked again.</summary>
    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(CheckScriptsCommand))]
    public partial bool IsChecking { get; private set; }

    /// <summary>Gets the file whose problems alone are listed, or <see langword="null"/> when every file's are.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(IsFiltered), nameof(FilterText), nameof(EmptyText))]
    [NotifyCanExecuteChangedFor(nameof(ShowAllCommand))]
    public partial string? FileFilter { get; private set; }

    /// <summary>Gets the tab title: <c>Problems</c> with its error and warning counts.</summary>
    public string Title => FormatTitle(this.ErrorCount, this.WarningCount);

    /// <summary>Gets what the errors' filter says, such as "3 errors".</summary>
    public string ErrorsLabel => CountOf(this.ErrorCount, "error");

    /// <summary>Gets what the warnings' filter says, such as "1 warning".</summary>
    public string WarningsLabel => CountOf(this.WarningCount, "warning");

    /// <summary>Gets a value indicating whether there are errors, when their filter shows.</summary>
    public bool HasErrors => this.ErrorCount != 0;

    /// <summary>Gets a value indicating whether there are warnings, when their filter shows.</summary>
    public bool HasWarnings => this.WarningCount != 0;

    /// <summary>Gets a value indicating whether no row is listed.</summary>
    public bool IsEmpty => this.Rows.Count == 0;

    /// <summary>Gets a value indicating whether only one file's problems are listed.</summary>
    public bool IsFiltered => this.FileFilter is not null;

    /// <summary>Gets what the panel says when it lists nothing.</summary>
    public string EmptyText => this.FileFilter is { } file ? $"No problems in {Path.GetFileName(file)}"
        : this.rows.All.Count == 0 ? "No problems"
        : "The filters hide every problem";

    /// <summary>Gets what the file filter says, such as "Only Car.glb".</summary>
    public string FilterText => this.FileFilter is { } file ? $"Only {Path.GetFileName(file)}" : string.Empty;

    /// <summary>Gets the load of the kept filters. It never fails.</summary>
    internal Task Loading { get; }

    /// <summary>Formats the tab title.</summary>
    /// <param name="errors">The number of errors.</param>
    /// <param name="warnings">The number of warnings.</param>
    /// <returns><c>Problems</c>, followed by the non-zero counts.</returns>
    public static string FormatTitle(int errors, int warnings)
    {
        var title = BaseTitle;
        if (errors > 0)
        {
            title += string.Create(CultureInfo.InvariantCulture, $"  ⛔ {errors}");
        }

        if (warnings > 0)
        {
            title += string.Create(CultureInfo.InvariantCulture, $"  ⚠ {warnings}");
        }

        return title;
    }

    /// <summary>Lists only the problems of one file, until <see cref="ShowAllCommand"/> lists them all again.</summary>
    /// <param name="file">The file's full path, as its problems name it.</param>
    public void ShowOnly(string file)
    {
        ArgumentException.ThrowIfNullOrEmpty(file);
        this.FileFilter = file;
        this.ShowRows();
    }

    /// <summary>Shows and expands the row of a problem, listing it when a filter hides it.</summary>
    /// <param name="problem">The problem.</param>
    /// <returns>Whether the panel knows the problem.</returns>
    public bool Request(AssetProblem problem)
    {
        ArgumentNullException.ThrowIfNull(problem);
        if (this.rows.All.FirstOrDefault(row => row.Problems.Contains(problem)) is not { } found)
        {
            return false;
        }

        if (!this.Rows.Contains(found))
        {
            this.ShowAll();
        }

        found.IsExpanded = found.Details is not null;
        // Asking again for the same row brings it into view again.
        this.Requested = null;
        this.Requested = found;
        return true;
    }

    /// <inheritdoc />
    public void Dispose()
    {
        foreach (var source in this.sources)
        {
            source.ProblemsChanged -= this.OnProblemsChanged;
        }

        foreach (var row in this.rows.All)
        {
            row.PropertyChanged -= this.OnRowChanged;
        }
    }

    private static string CountOf(int count, string noun)
        => string.Create(CultureInfo.CurrentCulture, $"{count} {noun}{(count == 1 ? string.Empty : "s")}");

    private bool CanCheckScripts() => !this.IsChecking && this.scripts is not null;

    [RelayCommand(CanExecute = nameof(CanCheckScripts))]
    private async Task CheckScriptsAsync()
    {
        this.IsChecking = true;
        try
        {
            await this.scripts!.RefreshAsync(force: true, this.session.Lifetime).ConfigureAwait(true);
        }
        finally
        {
            this.IsChecking = false;
        }
    }

    private bool CanShowAll() => this.IsFiltered;

    [RelayCommand(CanExecute = nameof(CanShowAll))]
    private void ShowAll()
    {
        this.FileFilter = null;
        this.ShowsErrors = true;
        this.ShowsWarnings = true;
        this.ShowRows();
    }

    partial void OnShowsErrorsChanged(bool value) => this.OnFiltersChanged();

    partial void OnShowsWarningsChanged(bool value) => this.OnFiltersChanged();

    private void OnFiltersChanged()
    {
        this.ShowRows();
        if (!this.isShowingKept)
        {
            this.kept.Keep(new Filters(this.ShowsErrors, this.ShowsWarnings));
        }
    }

    private async Task LoadAsync()
    {
        if (await this.kept.LoadAsync().ConfigureAwait(true) is { } stored)
        {
            this.isShowingKept = true;
            this.ShowsErrors = stored.Errors;
            this.ShowsWarnings = stored.Warnings;
            this.isShowingKept = false;
        }
    }

    private void OnProblemsChanged(object? sender, EventArgs args) => this.Refresh();

    // A row that finished a repair may have no problem left.
    private void OnRowChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (sender is ProblemRow { IsBusy: false, Problems.Count: 0 })
        {
            this.Refresh();
        }
    }

    private void Refresh()
    {
        var before = this.rows.All;
        this.rows.Update(this.sources.SelectMany(static source => source.Problems));
        foreach (var gone in before.Except(this.rows.All))
        {
            gone.PropertyChanged -= this.OnRowChanged;
        }

        foreach (var added in this.rows.All.Except(before))
        {
            added.PropertyChanged += this.OnRowChanged;
        }

        this.ErrorCount = this.rows.All.Count(static row => row.Severity == FindingSeverity.Error);
        this.WarningCount = this.rows.All.Count(static row => row.Severity == FindingSeverity.Warning);
        this.ShowRows();
    }

    private bool IsShown(ProblemRow row)
        => row.Severity switch
        {
            FindingSeverity.Error => this.ShowsErrors,
            FindingSeverity.Warning => this.ShowsWarnings,
            _ => true,
        }
        && (this.FileFilter is not { } file || row.Problems.Any(problem => string.Equals(problem.File, file, StringComparison.OrdinalIgnoreCase)));

    // Changes only what differs, so that the rows that stay keep their focus and place.
    private void ShowRows()
    {
        var shown = this.rows.All.Where(this.IsShown).ToList();
        foreach (var hidden in this.Rows.Except(shown).ToList())
        {
            _ = this.Rows.Remove(hidden);
        }

        for (var index = 0; index < shown.Count; index++)
        {
            var current = this.Rows.IndexOf(shown[index]);
            if (current < 0)
            {
                this.Rows.Insert(index, shown[index]);
            }
            else if (current != index)
            {
                this.Rows.Move(current, index);
            }
        }

        if (this.Requested is { } requested && !this.Rows.Contains(requested))
        {
            this.Requested = null;
        }

        this.OnPropertyChanged(nameof(this.IsEmpty));
        this.OnPropertyChanged(nameof(this.EmptyText));
    }

    /// <summary>The stored filters.</summary>
    /// <param name="Errors">Whether errors are listed.</param>
    /// <param name="Warnings">Whether warnings are listed.</param>
    internal sealed record Filters(bool Errors, bool Warnings);
}
