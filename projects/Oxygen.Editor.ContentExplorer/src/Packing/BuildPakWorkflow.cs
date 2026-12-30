// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Dialogs;
using Oxygen.Editor.ContentExplorer.Panes.ContentFolders;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.Data.Kept;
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
/// <param name="states">Keeps the record from one start to the next.</param>
/// <param name="documents">Saves the documents the cook reads, after asking; without it nothing is saved first.</param>
/// <param name="unsaved">Finds the unsaved documents the cook reads; without it nothing is saved first.</param>
public sealed class BuildPakWorkflow(
    IProjectSession session,
    IPakBuildService paks,
    IDialogService dialogs,
    IContentFoldersPane folders,
    KeptStates states,
    IDocumentArea? documents = null,
    IUnsavedCookInputs? unsaved = null) : IBuildPakWorkflow
{
    /// <summary>The output of each project's pak on this machine.</summary>
    public static readonly SettingKey<PakOutputSetting> OutputKey = new("ContentExplorer", "PakOutput");

    // The output is a fact of this machine; a stored value is used only for the project it was written for.
    private KeptState<PakOutputSetting> Output => field ??= states.ForProject(
        OutputKey,
        session.Context.SettingsScope,
        session.Context.ProjectId,
        new KeptStateOptions<PakOutputSetting> { IsUsable = static stored => stored.Path.Length > 0 });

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

        this.Output.Keep(new PakOutputSetting { ProjectId = project.ProjectId, Path = request.OutputPath });
        await this.Output.FlushAsync().ConfigureAwait(true);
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

    private async Task<PakBuildRequest> GetInitialRequestAsync(ProjectContext project)
    {
        var request = paks.GetDefaultRequest(project, session.Settings);
        return await this.Output.LoadAsync().ConfigureAwait(true) is { } stored ? request with { OutputPath = stored.Path } : request;
    }
}
