// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Dialogs;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentExplorer.Panes.ContentFolders;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Documents;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>
/// Build pak, from the Cook button: the mount table is checked first and a refusal lists the libraries that are not paks,
/// with Open mounts; otherwise the dialog asks for the output, remembered on this machine, and the content version, kept
/// in the project, then the documents the cook reads are saved and the pak is built.
/// </summary>
/// <param name="session">The open project.</param>
/// <param name="paks">The pak build.</param>
/// <param name="dialogs">Shows the dialogs and the output picker.</param>
/// <param name="folders">Opens the content mounts dialog.</param>
/// <param name="settings">Remembers the output on this machine.</param>
/// <param name="documents">Saves the documents the cook reads, after asking; without it nothing is saved first.</param>
/// <param name="unsaved">Finds the unsaved documents the cook reads; without it nothing is saved first.</param>
/// <param name="logger">The logger.</param>
public sealed partial class BuildPakWorkflow(
    IProjectSession session,
    IPakBuildService paks,
    IDialogService dialogs,
    IContentFoldersPane folders,
    IEditorSettingsManager settings,
    IDocumentArea? documents = null,
    IUnsavedCookInputs? unsaved = null,
    ILogger<BuildPakWorkflow>? logger = null) : IBuildPakWorkflow
{
    /// <summary>The output of each project's pak on this machine.</summary>
    public static readonly SettingKey<PakOutputSetting> OutputKey = new("ContentExplorer", "PakOutput");

    private readonly ILogger logger = (ILogger?)logger ?? NullLogger.Instance;

    /// <inheritdoc />
    public async Task<PakBuildResult?> BuildAsync()
    {
        var project = session.Context;
        var dependencies = paks.Check(project);
        if (dependencies.IsRefused)
        {
            await this.RefuseAsync(project, dependencies).ConfigureAwait(true);
            return null;
        }

        var model = new BuildPakViewModel(project.Name, await this.GetInitialRequestAsync(project).ConfigureAwait(true), session.Settings.Pak is null, dependencies.Paks, dialogs);
        var button = await dialogs.ShowAsync(
            new DialogSpec("Build pak", new BuildPakView { ViewModel = model })
            {
                PrimaryButtonText = "Build",
                CloseButtonText = "Cancel",
                DefaultButton = DialogButton.Primary,
                PrimaryAction = _ => Task.FromResult(model.Validate()),
            },
            session.Lifetime).ConfigureAwait(true);
        if (button != DialogButton.Primary || model.Request is not { } request || !ReferenceEquals(session.Context, project))
        {
            return null;
        }

        await this.RememberOutputAsync(project, request.OutputPath).ConfigureAwait(true);
        var cook = new CookRunRequest(CookTargetKind.Pak, ScopeUri: null) { Pak = request };
        if (documents is not null && unsaved is not null
            && !await documents.SaveBeforeAsync(SaveBeforeOperation.Cook, token => unsaved.FindAsync(cook, token), session.Lifetime).ConfigureAwait(true))
        {
            return null;
        }

        return await paks.BuildAsync(request, CancellationToken.None).ConfigureAwait(true);
    }

    private async Task RefuseAsync(ProjectContext project, PakDependencies dependencies)
    {
        var view = new BuildPakRefusalView { ViewModel = new BuildPakRefusalViewModel(project.Name, dependencies.Refusals) };
        var button = await dialogs.ShowAsync(
            new DialogSpec("Build pak", view)
            {
                PrimaryButtonText = "Open mounts…",
                CloseButtonText = "Close",
                DefaultButton = DialogButton.Close,
            },
            session.Lifetime).ConfigureAwait(true);
        if (button == DialogButton.Primary && ReferenceEquals(session.Context, project))
        {
            await folders.ManageMountsAsync().ConfigureAwait(true);
        }
    }

    // The output is a fact of this machine; a stored value is used only for the project it was written for.
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A preference-store failure leaves the default output, which the dialog shows.")]
    private async Task<PakBuildRequest> GetInitialRequestAsync(ProjectContext project)
    {
        var request = paks.GetDefaultRequest(project, session.Settings);
        try
        {
            var stored = await settings.LoadSettingAsync(OutputKey, project.SettingsScope, ct: session.Lifetime).ConfigureAwait(true);
            return stored is not null && stored.ProjectId == project.ProjectId && stored.Path.Length > 0 ? request with { OutputPath = stored.Path } : request;
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            this.LogOutputNotRead(ex);
            return request;
        }
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A preference-store failure does not stop the build; the next build starts from the default output.")]
    private async Task RememberOutputAsync(ProjectContext project, string output)
    {
        try
        {
            await settings.SaveSettingAsync(OutputKey, new PakOutputSetting { ProjectId = project.ProjectId, Path = output }, project.SettingsScope, ct: session.Lifetime).ConfigureAwait(true);
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            this.LogOutputNotSaved(ex);
        }
    }
}
