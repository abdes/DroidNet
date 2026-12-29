// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Assets;
using Oxygen.Managed.Assets.Catalog;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>
/// The models of the session's project whose import record cannot be read, listed in the Problems pane with why, so that
/// the user learns of them without looking for them.
/// </summary>
/// <remarks>
/// The session activates it: it looks when the project opens, after each change of the project's mounts, after each change
/// of a record's file, and as soon as a reimport ends, which takes the repaired ones off the list.
/// </remarks>
public sealed class UnreadableModelRecords : IAssetProblemSource, IDisposable
{
    private readonly IProjectSession session;
    private readonly ICookRunService runs;
    private readonly IDisposable catalogChanges;
    private readonly SubscriberEvent<EventHandler> problemsChanged = new();
    private readonly Lock gate = new();
    private ImmutableArray<AssetProblem> problems = [];
    private bool disposed;

    /// <summary>Initializes a new instance of the <see cref="UnreadableModelRecords"/> class.</summary>
    /// <param name="session">The project session, whose project's records are read.</param>
    /// <param name="runs">The session's cook runs, whose reimports write records.</param>
    /// <param name="catalog">The asset catalog, whose changes tell that a record's file changed.</param>
    public UnreadableModelRecords(IProjectSession session, ICookRunService runs, IAssetCatalog catalog)
    {
        ArgumentNullException.ThrowIfNull(session);
        ArgumentNullException.ThrowIfNull(runs);
        ArgumentNullException.ThrowIfNull(catalog);
        this.session = session;
        this.runs = runs;
        runs.RunChanged += this.OnRunChanged;
        session.ContextChanged += this.OnContextChanged;
        this.catalogChanges = catalog.Changes.Subscribe(this.OnCatalogChange);
        this.LookInBackground();
    }

    /// <inheritdoc/>
    public event EventHandler? ProblemsChanged
    {
        add => this.problemsChanged.Add(value);
        remove => this.problemsChanged.Remove(value);
    }

    /// <inheritdoc/>
    public IReadOnlyList<AssetProblem> Problems => this.problems;

    /// <summary>Reads the project's records again.</summary>
    public void Look()
    {
        lock (this.gate)
        {
            if (this.disposed)
            {
                return;
            }

            ImmutableArray<AssetProblem> found = [.. new ModelImportRecords(this.session.Context).UnreadableModels.Select(static problem => new UnreadableModelRecordProblem(problem))];
            if (found.SequenceEqual(this.problems))
            {
                return;
            }

            _ = ImmutableInterlocked.InterlockedExchange(ref this.problems, found);
        }

        this.problemsChanged.Invoke(handler => handler(this, EventArgs.Empty));
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.session.ContextChanged -= this.OnContextChanged;
        this.runs.RunChanged -= this.OnRunChanged;
        this.catalogChanges.Dispose();
        lock (this.gate)
        {
            this.disposed = true;
        }
    }

    private static bool IsRecord(AssetPath path) => AssetFileTypes.Is(path.Name, AssetFileCategory.ImportSettings);

    private void OnContextChanged(object? sender, EventArgs args) => this.LookInBackground();

    private void OnRunChanged(object? sender, CookRunChangedEventArgs args)
    {
        if (args.Run is { IsCompleted: true, Request.IsReimport: true })
        {
            this.LookInBackground();
        }
    }

    private void OnCatalogChange(AssetChange change)
    {
        if (change.Kind != AssetChangeKind.Listed && (IsRecord(change.Identity) || (change.PreviousIdentity is { } previous && IsRecord(previous))))
        {
            this.LookInBackground();
        }
    }

    private void LookInBackground() => _ = Task.Run(this.Look, CancellationToken.None);
}
