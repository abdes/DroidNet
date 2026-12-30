// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using Oxygen.Editor.Assets;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.Documents;
using Oxygen.Editor.Pickers;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>Repairs references that name the same missing asset by picking the asset they should name, as one Undo
/// step.</summary>
public sealed partial class ReferenceRetarget : ObservableObject
{
    private const string UndoLabel = "Retarget";

    private readonly IReadOnlyList<UnresolvedReference> references;
    private readonly RetargetServices services;
    private readonly IProjectSession session;
    private readonly ProblemOutcome outcome;
    private IDisposable? assets;

    /// <summary>Initializes a new instance of the <see cref="ReferenceRetarget"/> class.</summary>
    /// <param name="references">References with the same text; those the project cannot rewrite are left as they are.</param>
    /// <param name="services">What offers the assets and rewrites the references.</param>
    /// <param name="session">The project session.</param>
    /// <param name="outcome">Where a refusal is said.</param>
    public ReferenceRetarget(IReadOnlyList<UnresolvedReference> references, RetargetServices services, IProjectSession session, ProblemOutcome outcome)
    {
        ArgumentNullException.ThrowIfNull(references);
        ArgumentNullException.ThrowIfNull(services);
        this.references = [.. references.Where(reference => AssetKinds.FromFileName(reference.Written) != AssetKind.Unknown && services.Relocation.CanRetarget(reference))];
        this.services = services;
        this.session = session;
        this.outcome = outcome;
    }

    /// <summary>Gets a value indicating whether a reference can be rewritten.</summary>
    public bool IsAvailable => this.references.Count != 0;

    /// <summary>Gets the assets to pick from: those of the kind the references name.</summary>
    public AssetPickerModel Choices { get; } = new(static asset => AssetChoice.For(asset, asset.TypeDisplayName, "\uE8A5"));

    /// <summary>Fills the choices and follows the project's assets, before the picker opens: a picker refuses a change of
    /// its choice lists while a flyout attaches them.</summary>
    public void Begin()
    {
        this.End();
        if (!this.IsAvailable)
        {
            return;
        }

        var written = this.references[0].Written;
        var rule = AssetRule.For(AssetKinds.FromFileName(written));
        var context = SynchronizationContext.Current;
        this.assets = this.services.Assets.Items.Subscribe(items =>
        {
            if (context is null)
            {
                this.Choices.Update(rule.Apply(items));
            }
            else
            {
                context.Post(_ => this.Choices.Update(rule.Apply(items)), state: null);
            }
        });
        this.Choices.SearchText = RelocationPaths.GetDisplayName(written[(written.LastIndexOf('/') + 1)..]);
    }

    /// <summary>Stops following the assets, once the picker closed.</summary>
    public void End()
    {
        this.assets?.Dispose();
        this.assets = null;
    }

    /// <summary>Rewrites the references to name an asset, after asking to save the documents they are in.</summary>
    /// <param name="target">The picked asset.</param>
    /// <returns>A task that completes when the files are rewritten or the change was refused.</returns>
    public async Task ApplyAsync(AssetPath target)
    {
        ArgumentNullException.ThrowIfNull(target);
        this.outcome.Clear();
        if (!await this.services.Documents.SaveBeforeAsync(SaveBeforeOperation.Retarget, _ => Task.FromResult(this.services.Relocation.FindUnsavedDocuments()), this.session.Lifetime).ConfigureAwait(true))
        {
            this.outcome.Report("Nothing was changed: the documents were not saved.");
            return;
        }

        try
        {
            _ = await this.services.Relocation.RetargetAsync(this.references, target, UndoLabel, this.services.Histories.GlobalHistory, this.session.Lifetime).ConfigureAwait(true);
        }
        catch (AssetRelocationException failure)
        {
            this.outcome.Report(failure.Message);
        }
    }
}
