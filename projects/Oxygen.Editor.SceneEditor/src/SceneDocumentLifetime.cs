// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects;
using Oxygen.Editor.Scenes.Views;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.SceneEditor;

/// <summary>
///     The scene policy of a window's documents, over the window's document area: a scene that failed to replace the one
///     it closed leaves the window without a scene, from which the previous one can be opened again.
/// </summary>
/// <remarks>
///     The window shows one scene at a time: the scene editor's descriptor allows one document per area, so opening a
///     scene replaces the shown one.
/// </remarks>
public sealed class SceneDocumentLifetime : ISceneAvailability, IDisposable
{
    private readonly IDocumentArea area;
    private readonly IProjectSession session;
    private (Guid ProjectId, FileSystemPath ProjectRoot, AssetPath Scene)? previousScene;
    private bool disposed;

    /// <summary>Initializes a new instance of the <see cref="SceneDocumentLifetime"/> class.</summary>
    /// <param name="area">The window's document area, which opens and places its documents.</param>
    /// <param name="session">The project session the window belongs to.</param>
    public SceneDocumentLifetime(IDocumentArea area, IProjectSession session)
    {
        ArgumentNullException.ThrowIfNull(area);
        this.area = area;
        this.session = session;

        this.area.Placed += this.OnPlaced;
    }

    /// <inheritdoc/>
    public event EventHandler<SceneUnavailableEventArgs>? SceneUnavailable;

    /// <inheritdoc/>
    public async Task<bool> ReloadPreviousAsync()
        => this.previousScene is { } previous
            && this.session.Context.ProjectId == previous.ProjectId
            && this.session.Context.ProjectRoot == previous.ProjectRoot
            && (await this.area.OpenAsync(previous.Scene).ConfigureAwait(true)).Succeeded;

    /// <inheritdoc/>
    public void Dispose()
    {
        if (this.disposed)
        {
            return;
        }

        this.disposed = true;
        this.area.Placed -= this.OnPlaced;
    }

    // Scenes are the only documents that replace others, so a placement that replaced documents replaced scenes.
    private void OnPlaced(object? sender, DocumentPlacedEventArgs args)
    {
        var placement = args.Placement;
        if (placement.Replaced.Count == 0)
        {
            return;
        }

        var project = this.session.Context;
        this.previousScene = (project.ProjectId, project.ProjectRoot, placement.Replaced[^1]);
        if (!placement.Succeeded)
        {
            this.SceneUnavailable?.Invoke(this, new SceneUnavailableEventArgs(canReloadPrevious: true));
        }
    }
}
