// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Assets.Catalog;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>
/// The models of the session whose last reimport failed, listed in the Problems pane until one succeeds, whoever asked for
/// it: a reimport that failed is otherwise seen only by who looks at its cook run.
/// </summary>
public sealed class FailedModelReimports : IAssetProblemSource, IDisposable
{
    private readonly IProjectSession session;
    private readonly ICookRunService runs;
    private readonly IDisposable catalogChanges;
    private readonly SubscriberEvent<EventHandler> problemsChanged = new();
    private readonly Lock gate = new();
    private ImmutableSortedDictionary<AssetPath, ModelReimportFailedProblem> failed = ImmutableSortedDictionary<AssetPath, ModelReimportFailedProblem>.Empty;

    /// <summary>Initializes a new instance of the <see cref="FailedModelReimports"/> class.</summary>
    /// <param name="session">The project session, whose project holds the models.</param>
    /// <param name="runs">The session's cook runs, which reimports are.</param>
    /// <param name="catalog">The asset catalog, whose changes tell that a model is gone.</param>
    public FailedModelReimports(IProjectSession session, ICookRunService runs, IAssetCatalog catalog)
    {
        ArgumentNullException.ThrowIfNull(session);
        ArgumentNullException.ThrowIfNull(runs);
        ArgumentNullException.ThrowIfNull(catalog);
        this.session = session;
        this.runs = runs;
        runs.RunChanged += this.OnRunChanged;
        this.catalogChanges = catalog.Changes.Subscribe(this.OnCatalogChange);
    }

    /// <inheritdoc/>
    public event EventHandler? ProblemsChanged
    {
        add => this.problemsChanged.Add(value);
        remove => this.problemsChanged.Remove(value);
    }

    /// <inheritdoc/>
    public IReadOnlyList<AssetProblem> Problems => [.. this.failed.Values];

    /// <inheritdoc/>
    public void Dispose()
    {
        this.runs.RunChanged -= this.OnRunChanged;
        this.catalogChanges.Dispose();
    }

    private static string ReasonOf(CookRunSnapshot run)
        => run.Diagnostics.FirstOrDefault(static issue => issue.Severity >= DiagnosticSeverity.Error)?.Message ?? "The Cooking panel shows its output.";

    // A cancelled run says nothing about the model, so what was known stays.
    private void OnRunChanged(object? sender, CookRunChangedEventArgs args)
    {
        if (args.Run is not { IsCompleted: true, Request: { IsReimport: true, ScopeUri: { } model } } run)
        {
            return;
        }

        this.Change(failed => run.State switch
        {
            CookRunState.Failed => failed.SetItem(model, new(model, ReasonOf(run))),
            CookRunState.Succeeded or CookRunState.SucceededWithWarnings or CookRunState.UpToDate => failed.Remove(model),
            _ => failed,
        });
    }

    // A model that was deleted, moved or renamed has nothing to try again.
    private void OnCatalogChange(AssetChange change)
    {
        if (change.Kind is AssetChangeKind.Removed or AssetChangeKind.Relocated && !this.failed.IsEmpty)
        {
            var project = this.session.Context;
            this.Change(failed => failed.RemoveRange(failed.Keys.Where(model => !CookInputResolver.HasProjectSource(project, model))));
        }
    }

    private void Change(Func<ImmutableSortedDictionary<AssetPath, ModelReimportFailedProblem>, ImmutableSortedDictionary<AssetPath, ModelReimportFailedProblem>> change)
    {
        lock (this.gate)
        {
            var updated = change(this.failed);
            if (ReferenceEquals(updated, this.failed))
            {
                return;
            }

            this.failed = updated;
        }

        this.problemsChanged.Invoke(handler => handler(this, EventArgs.Empty));
    }
}
