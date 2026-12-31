// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentExplorer;

/// <summary>
/// The folders of the project as the author left them: the selected ones, and which are open in the tree. The project's own row
/// is <see cref="Assets.AssetCatalog.ProjectFiles"/>.
/// </summary>
/// <param name="session">The project session.</param>
/// <param name="states">Keeps the record from one start to the next.</param>
public sealed class KeptFolders(IProjectSession session, KeptStates states)
{
    /// <summary>The identity of the folders in the settings of a project.</summary>
    internal static readonly SettingKey<Record> Key = new("ContentExplorer", "Folders");

    private readonly Dictionary<AssetPath, bool> open = [];
    private Task? loading;

    /// <summary>Gets the selected folders, none of them for the whole project, or <see langword="null"/> when nothing was kept yet.</summary>
    public IReadOnlyList<AssetPath>? Selected { get; private set; }

    private KeptState<Record> Kept => field ??= states.ForProject(
        Key,
        session.Context.SettingsScope,
        session.Context.ProjectId,
        new KeptStateOptions<Record> { IsUsable = static stored => stored is { Selected: not null, Open: not null } });

    /// <summary>Reads the folders once; later calls return the same load.</summary>
    /// <returns>The load, which never fails: without a usable record, nothing was kept.</returns>
    public Task EnsureLoadedAsync() => this.loading ??= this.LoadAsync();

    /// <summary>Tells whether the author left a folder open.</summary>
    /// <param name="folder">The folder.</param>
    /// <returns>Whether it was open, or <see langword="null"/> when they never opened or closed it.</returns>
    public bool? IsOpen(AssetPath folder) => this.open.TryGetValue(folder, out var isOpen) ? isOpen : null;

    /// <summary>Keeps that the author opened or closed a folder.</summary>
    /// <param name="folder">The folder.</param>
    /// <param name="isOpen">Whether it is open now.</param>
    public void KeepOpen(AssetPath folder, bool isOpen)
    {
        this.open[folder] = isOpen;
        this.Keep();
    }

    /// <summary>Keeps which folders are selected.</summary>
    /// <param name="folders">The selected folders, none of them for the whole project.</param>
    public void KeepSelected(IEnumerable<AssetPath> folders)
    {
        AssetPath[] selected = [.. folders.Order()];
        if (this.Selected?.SequenceEqual(selected) != true)
        {
            this.Selected = selected;
            this.Keep();
        }
    }

    private void Keep() => this.Kept.Keep(new Record(session.Context.ProjectId, this.Selected ?? [], new Dictionary<AssetPath, bool>(this.open)));

    private async Task LoadAsync()
    {
        if (await this.Kept.LoadAsync().ConfigureAwait(true) is not { } stored)
        {
            return;
        }

        this.Selected = stored.Selected;
        foreach (var (folder, isOpen) in stored.Open)
        {
            this.open[folder] = isOpen;
        }
    }

    /// <summary>The stored folders.</summary>
    /// <param name="ProjectId">The project they belong to; a path can be reused by another one.</param>
    /// <param name="Selected">The selected folders.</param>
    /// <param name="Open">The folders that the author opened or closed, and whether they are open.</param>
    internal sealed record Record(Guid ProjectId, IReadOnlyList<AssetPath> Selected, IReadOnlyDictionary<AssetPath, bool> Open) : IProjectRecord;
}
