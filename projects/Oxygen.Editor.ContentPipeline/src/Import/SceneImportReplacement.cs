// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>The existing retained source and byte baseline explicitly reviewed for replacement.</summary>
public sealed class SceneImportReplacement
{
    private SceneImportReplacement(AssetPath sourceUri, string bundleRoot, string primaryRelativePath, ModelImportRecord record, CookRootImage before)
    {
        this.SourceUri = sourceUri;
        this.BundleRoot = bundleRoot;
        this.PrimaryRelativePath = primaryRelativePath;
        this.Record = record;
        this.Before = before;
    }

    /// <summary>Gets the stable source identity preserved by replacement.</summary>
    public AssetPath SourceUri { get; }

    /// <summary>Gets the cook path of the folder that holds the model and its files, such as <c>/Content/Models/Ship</c>.</summary>
    public string BundleRoot { get; }

    /// <summary>Gets the model's primary source file, relative to <see cref="BundleRoot"/>.</summary>
    public string PrimaryRelativePath { get; }

    /// <summary>Gets the model's import record, which the replacement keeps.</summary>
    public ModelImportRecord Record { get; }

    /// <summary>Gets the reviewed source byte identities.</summary>
    internal CookRootImage Before { get; }

    /// <summary>Identifies one exclusively owned retained model without changing any source or output.</summary>
    /// <param name="project">The reviewed project.</param>
    /// <param name="folder">The authoring folder holding the bundle.</param>
    /// <param name="bundleName">The colliding bundle folder's name.</param>
    /// <param name="cancellationToken">Cancels read-only review.</param>
    /// <returns>The exact replacement target.</returns>
    public static async Task<SceneImportReplacement> ReviewAsync(ProjectContext project, AssetPath folder, string bundleName, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(project);
        var root = ImportSourceRetention.ResolveDestination(project, folder, bundleName);
        var bundle = FileSystemPath.From(root);
        var before = await CookRootImage.CaptureAsync(root, copyTo: null, cancellationToken).ConfigureAwait(false);
        var imported = new ModelImportRecords(project);
        var records = imported.Known
            .Where(record => FileSystemPath.From(record.SourcePath) is var source && source != bundle && source.IsSameOrInside(bundle))
            .ToArray();
        if (records.Length == 0 && imported.UnreadableModels.FirstOrDefault(problem => FileSystemPath.From(problem.RecordPath).IsSameOrInside(bundle)) is { } unreadable)
        {
            throw new ModelRecordUnreadableException(unreadable);
        }

        if (!before.Exists || records.Length != 1)
        {
            throw new InvalidDataException("The existing folder must contain one configured model. Choose another name or import the existing source in place.");
        }

        var record = records[0];
        var primary = FileSystemPath.From(record.SourcePath).GetPathBelow(bundle);

        // The model owns what its last import read: its primary and every file beside it that the import used.
        var owned = OwnedFiles(record, bundle).ToHashSet(FileSystemPath.NameComparer);
        var unrelated = before.Files.Keys.FirstOrDefault(path => !owned.Contains(path));
        if (unrelated is not null)
        {
            throw new InvalidDataException($"The retained folder also contains '{unrelated}', which this import does not own. Move it before replacing this source.");
        }

        var after = await CookRootImage.CaptureAsync(root, copyTo: null, cancellationToken).ConfigureAwait(false);
        if (!before.Matches(after))
        {
            throw new IOException("The retained source changed during review. Review it again.");
        }

        return new(record.Identity, CookPaths.Of(project, bundle), primary, record, before);
    }

    /// <summary>Gets this replacement with the folder as it is now, after the model's record, which lies in it, was saved.</summary>
    /// <param name="project">The reviewed project.</param>
    /// <param name="cancellationToken">Cancels the capture.</param>
    /// <returns>The replacement to cook.</returns>
    internal async Task<SceneImportReplacement> AfterRecordSavedAsync(ProjectContext project, CancellationToken cancellationToken)
    {
        var root = CookPaths.FileOf(project, this.BundleRoot).FullPath;
        var saved = await CookRootImage.CaptureAsync(root, copyTo: null, cancellationToken).ConfigureAwait(false);
        return new(this.SourceUri, this.BundleRoot, this.PrimaryRelativePath, this.Record, saved);
    }

    // What the model owns in its folder: its record, its primary, and every file its last import read.
    private static IEnumerable<string> OwnedFiles(ModelImportRecord record, FileSystemPath bundle)
    {
        var folder = Path.GetDirectoryName(record.SourcePath)!;
        return (record.Settings.SourceFingerprint?.Files ?? [])
            .Select(file => FileSystemPath.From(Path.GetFullPath(Path.Combine(folder, file.Path))))
            .Append(FileSystemPath.From(record.SourcePath))
            .Append(FileSystemPath.From(record.RecordPath))
            .Where(path => path != bundle && path.IsSameOrInside(bundle))
            .Select(path => path.GetPathBelow(bundle));
    }
}
