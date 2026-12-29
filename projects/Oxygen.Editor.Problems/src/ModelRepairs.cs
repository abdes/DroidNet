// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems;

/// <summary>Repairs the models Problems lists, and shows them: each repair is an import the Cooking panel follows.</summary>
/// <param name="session">The project session whose models are repaired.</param>
/// <param name="pipeline">Imports the models.</param>
/// <param name="prompt">Asks for the settings of a model whose own are lost.</param>
/// <param name="reveal">Shows a model where the user browses assets.</param>
public sealed class ModelRepairs(IProjectSession session, IContentPipelineService pipeline, IModelImportPrompt prompt, IAssetReveal reveal)
{
    /// <summary>Imports a model again with everything that can be read of its import record.</summary>
    /// <param name="model">The model's identity.</param>
    /// <returns>Why it failed, or <see langword="null"/> when the model was imported.</returns>
    /// <exception cref="OperationCanceledException">The import was cancelled.</exception>
    public Task<string?> ReimportAsync(AssetPath model)
        => AttemptAsync(async () => FailureOf(await pipeline.ReimportSourceAsync(model, session.Context, session.Lifetime).ConfigureAwait(true)));

    /// <summary>Asks for the settings of a model whose own are lost, then imports it with them.</summary>
    /// <param name="model">The model's identity.</param>
    /// <returns>Why it failed, or <see langword="null"/> when the model was imported or the user changed their mind.</returns>
    /// <exception cref="OperationCanceledException">The import was cancelled.</exception>
    public Task<string?> ChooseSettingsAsync(AssetPath model)
    {
        ArgumentNullException.ThrowIfNull(model);
        return AttemptAsync(async () =>
        {
            var project = session.Context;
            var source = project.Find(model)?.File.FullPath;
            var plan = await prompt.ShowAsync(
                new ModelImportPromptRequest(model.Parent!) { Files = source is not null && project.FileSystem.File.Exists(source) ? [source] : [] },
                session.Lifetime).ConfigureAwait(true);
            if (plan is null)
            {
                return null;
            }

            var requests = new List<SceneImportRequest>(plan.Models.Length);
            foreach (var choice in plan.Models)
            {
                requests.Add(await SceneImportRequest.FromChoiceAsync(project, choice, session.Lifetime).ConfigureAwait(true));
            }

            var results = await pipeline.ImportSourcesAsync(requests, plan.Run, session.Lifetime).ConfigureAwait(true);
            return results.Select(FailureOf).FirstOrDefault(static failure => failure is not null);
        });
    }

    /// <summary>Shows a model where the user browses assets.</summary>
    /// <param name="model">The model's identity.</param>
    /// <returns>Whether it was shown.</returns>
    public Task<bool> ShowAsync(AssetPath model) => reveal.RevealAsync([model]);

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "This user-command boundary reports failures; the coordinator owns the work and its recovery.")]
    private static async Task<string?> AttemptAsync(Func<Task<string?>> repair)
    {
        try
        {
            return await repair().ConfigureAwait(true);
        }
        catch (Exception failure) when (failure is not OperationCanceledException)
        {
            return failure.Message;
        }
    }

    private static string? FailureOf(ContentCookResult result)
        => result.Status is not (OperationStatus.Failed or OperationStatus.PartiallySucceeded) ? null
            : result.Diagnostics.FirstOrDefault(static issue => issue.Severity >= DiagnosticSeverity.Error)?.Message ?? "The Cooking panel shows its output.";
}
