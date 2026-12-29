// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>The reviewed source and destination for one explicit model import.</summary>
/// <param name="Project">The project whose destination the user reviewed.</param>
/// <param name="SourcePath">The selected primary source file.</param>
/// <param name="Name">The source bundle and output folder name.</param>
/// <param name="DestinationFolder">The authoring folder containing this model's output folder.</param>
public sealed record SceneImportRequest(ProjectContext Project, string SourcePath, string Name, AssetPath DestinationFolder)
{
    /// <summary>Creates the request of what the user chose in the Import model dialog, reviewing again the model it
    /// replaces.</summary>
    /// <param name="project">The project to import into.</param>
    /// <param name="choice">What the user chose for one model.</param>
    /// <param name="cancellationToken">Cancels the review.</param>
    /// <returns>The request.</returns>
    /// <exception cref="InvalidOperationException">The model to replace changed since it was chosen.</exception>
    public static async Task<SceneImportRequest> FromChoiceAsync(ProjectContext project, ModelImportChoice choice, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(choice);
        var request = new SceneImportRequest(project, choice.SourcePath, choice.Name, choice.DestinationFolder)
        {
            Settings = choice.Settings,
            ReplacesUnreadableRecord = choice.ReplacesUnreadableRecord,
        };
        if (choice.Replaces is not { } replaced)
        {
            return request;
        }

        var replacement = await SceneImportReplacement.ReviewAsync(project, choice.DestinationFolder, choice.Name, cancellationToken).ConfigureAwait(false);
        return replacement.SourceUri == replaced
            ? request with { Replacement = replacement }
            : throw new InvalidOperationException($"The model {choice.Name} would replace changed since its replacement was chosen. Choose Replace again.");
    }

    /// <summary>Gets the existing source explicitly reviewed for replacement, or null for a new import.</summary>
    public SceneImportReplacement? Replacement { get; init; }

    /// <summary>Gets the model import settings chosen for the model, its name included: a new model's record is created
    /// with them, and a replaced model's record takes them before the replacement cooks. Null keeps the defaults of a
    /// new model, or the replaced model's own settings.</summary>
    public JsonElement? Settings { get; init; }

    /// <summary>Gets a value indicating whether a new record may replace the model's import record when that one cannot be
    /// read, which loses its settings; otherwise the import is refused.</summary>
    public bool ReplacesUnreadableRecord { get; init; }

    /// <summary>Gets the ImportTool's execution settings the import runs with.</summary>
    public ImportRunSettings Run { get; init; } = ImportRunSettings.None;

    /// <summary>Gets the source identity kept from the first attempt through the record's creation and retries; it names
    /// the model's import record.</summary>
    internal Guid SourceIdentity { get; init; } = Guid.CreateVersion7();

    /// <summary>Gets private incoming source preserved by a previous failed replacement attempt.</summary>
    internal string? ReplacementCandidatePath { get; init; }

    /// <summary>Gets source facts retained by an earlier attempt in this editor session.</summary>
    internal RetainedImportSource? RetainedSource { get; init; }
}
