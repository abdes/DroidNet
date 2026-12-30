// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>The rows of the project's problems, one for each cause. A row stays the same object while its cause lasts, so
/// the list keeps its place and what the user expanded.</summary>
/// <param name="factory">Creates the rows.</param>
public sealed class ProblemRows(ProblemRowFactory factory)
{
    private Dictionary<object, ProblemRow> rowsByCause = [];

    /// <summary>Gets the rows, the most serious first, then by file and line.</summary>
    public IReadOnlyList<ProblemRow> All { get; private set; } = [];

    /// <summary>Takes the project's problems as they are now.</summary>
    /// <param name="problems">The problems of every source.</param>
    public void Update(IEnumerable<AssetProblem> problems)
    {
        ArgumentNullException.ThrowIfNull(problems);
        var next = new Dictionary<object, ProblemRow>();
        foreach (var cause in WithoutLostModels([.. problems.Distinct()]).GroupBy(ProblemRowFactory.CauseOf))
        {
            next.Add(cause.Key, this.RowOf(cause.Key, [.. cause]));
        }

        // A row that is repairing its last problem stays until it is done.
        foreach (var (cause, row) in this.rowsByCause.Where(entry => entry.Value.IsBusy && !next.ContainsKey(entry.Key)))
        {
            _ = row.TryUpdate([]);
            next.Add(cause, row);
        }

        this.rowsByCause = next;
        this.All =
        [
            .. next.Values.OrderByDescending(static row => row.Severity)
                .ThenBy(static row => row.Problems.Count == 0 ? null : row.Problems[0].File, StringComparer.OrdinalIgnoreCase)
                .ThenBy(static row => row.Problems.Count == 0 ? 0 : row.Problems[0].Line ?? 0),
        ];
    }

    // Trying again does not help a model whose settings are lost: it says so, and not that its reimport failed.
    private static IEnumerable<AssetProblem> WithoutLostModels(AssetProblem[] problems)
    {
        var lost = problems.OfType<UnreadableModelRecordProblem>().Where(static problem => problem.Record.Recovered is null).Select(static problem => problem.Model).ToHashSet();
        return problems.Where(problem => problem is not ModelReimportFailedProblem failed || !lost.Contains(failed.Model));
    }

    private ProblemRow RowOf(object cause, IReadOnlyList<AssetProblem> problems)
    {
        var known = this.rowsByCause.GetValueOrDefault(cause);
        if (known?.TryUpdate(problems) == true)
        {
            return known;
        }

        var row = factory.Create(problems);
        row.IsExpanded = known?.IsExpanded == true;
        return row;
    }
}
