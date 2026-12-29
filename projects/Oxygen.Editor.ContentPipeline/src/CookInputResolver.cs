// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Managed.Assets;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline;

/// <summary>
/// Resolves an asset to the source the cook reads: any path of the asset (its identity or one of its files) names the
/// asset by <see cref="AssetFileTypes.ToIdentity"/>, and the project holds its source where
/// <see cref="ProjectAssetFiles.FindSource"/> finds it.
/// </summary>
internal static class CookInputResolver
{
    /// <summary>Maps a project-owned physical source to its virtual path.</summary>
    /// <param name="project">The owning project and mount declarations.</param>
    /// <param name="source">The absolute source path.</param>
    /// <returns>The source's virtual path, or null outside authoring mounts.</returns>
    public static AssetPath? FindAuthoringSourceUri(ProjectContext project, FileSystemPath source)
        => FindAuthoringFile(project.FindByFilePath(source))?.Path;

    /// <summary>Tests whether a path belongs to a declared authoring mount.</summary>
    /// <param name="project">The declared authoring mounts.</param>
    /// <param name="uri">The path to test.</param>
    /// <returns>Whether the path is below an authoring mount.</returns>
    public static bool IsAuthoringUri(ProjectContext project, AssetPath uri)
        => FindAuthoringFile(project.Find(uri)) is not null;

    /// <summary>Tests whether the project holds the source an asset cooks from.</summary>
    /// <param name="project">The declared authoring mounts.</param>
    /// <param name="uri">The asset's identity, or a path of one of its files.</param>
    /// <returns>Whether the asset's source exists in an authoring mount.</returns>
    public static bool HasProjectSource(ProjectContext project, AssetPath uri)
        => FindAuthoringFile(project.FindSource(AssetFileTypes.ToIdentity(uri))) is not null;

    /// <summary>Resolves the source an asset cooks from.</summary>
    /// <param name="project">The owning project and mount declarations.</param>
    /// <param name="uri">The asset's identity, or a path of one of its files.</param>
    /// <param name="role">The input's role in the requested closure.</param>
    /// <returns>The cook input: the source's path, kind and file, and the identity it cooks to.</returns>
    /// <exception cref="CookMountUnavailableException">The asset's source mount is not bound, or its folder is missing.</exception>
    /// <exception cref="Import.ModelRecordUnreadableException">The asset is a model whose import record cannot be read.</exception>
    /// <exception cref="InvalidDataException">The asset has no source the cook can read in this project.</exception>
    public static ContentCookInput Resolve(ProjectContext project, AssetPath uri, ContentCookInputRole role)
    {
        if (TryResolveScript(project, uri, role) is { } script)
        {
            return script;
        }

        var identity = AssetFileTypes.ToIdentity(uri);
        if (!HasAuthoringMount(project, identity.Mount))
        {
            if (project.Mounts.FirstOrDefault(mount => mount.Kind == MountKind.Source
                    && string.Equals(mount.Name, identity.Mount, StringComparison.Ordinal)) is { } unavailable)
            {
                throw new CookMountUnavailableException(unavailable);
            }

            throw new InvalidDataException($"Cook dependency '{uri}' refers to an unknown authoring mount.");
        }

        if (Models.ModelImportRecords.FindUnreadable(project, identity) is { } problem)
        {
            throw new Import.ModelRecordUnreadableException(problem);
        }

        // A missing source is still the file the asset would cook from, so the cook reports it missing, and a cook of
        // a deleted source retires what it published. A deleted script is the script source that was requested.
        var location = FindAuthoringFile(AssetFileTypes.Is(identity.Name, AssetFileCategory.Model) ? ModelSourceOf(project, identity)
            : uri != identity && AssetFileTypes.SourcesOf(identity).Contains(uri) ? project.Find(uri) : project.LocateSource(identity));
        var kind = location is null || AssetFileTypes.Is(location.Path.Name, AssetFileCategory.Cooked) ? ContentCookAssetKind.Unknown : ContentCookAssetKinds.Of(location.Path.Name);
        if (kind == ContentCookAssetKind.Unknown)
        {
            throw new InvalidDataException($"Unsupported cook dependency '{uri}'.");
        }

        return new(identity, kind, identity.Mount, CookPaths.Of(project, location!.File), location.File, role);
    }

    /// <summary>Resolves a container's product to the container that cooks it: a model's mesh or material
    /// (<c>/Content/Ship/Ship.glb/Paint.omat</c>), or an input source's action or mapping context
    /// (<c>/Content/Player.input/Jump.oiact</c>).</summary>
    /// <param name="project">The owning project and mount declarations.</param>
    /// <param name="uri">The product's identity.</param>
    /// <param name="role">The container's role in the requested closure.</param>
    /// <returns>The container's input, or null when the identity is not a product of a container with its source in
    /// an authoring mount. A model produces nothing until a model import record names it.</returns>
    public static ContentCookInput? ResolveContainer(ProjectContext project, AssetPath uri, ContentCookInputRole role)
    {
        if (AssetFileTypes.ContainerOf(uri) is not { } container || !HasAuthoringMount(project, container.Mount)
            || !HasProjectSource(project, container)
            || (AssetFileTypes.Is(container.Name, AssetFileCategory.Model) && Import.ModelRecordLookup.TryFind(project, container) is null))
        {
            return null;
        }

        return Resolve(project, container, role);
    }

    /// <summary>Resolves a script to its source: <c>/Content/Player/move.oscript</c> cooks from
    /// <c>Content/Player/move.lua</c> or <c>move.luau</c>.</summary>
    /// <param name="project">The owning project and mount declarations.</param>
    /// <param name="uri">The script's identity, or its source.</param>
    /// <param name="role">The input's role in the requested closure.</param>
    /// <returns>The script input, or null when the path is not a script with a source in an authoring mount.</returns>
    public static ContentCookInput? TryResolveScript(ProjectContext project, AssetPath uri, ContentCookInputRole role)
    {
        var identity = AssetFileTypes.ToIdentity(uri);
        if (ContentCookAssetKinds.Of(identity.Name) != ContentCookAssetKind.Script
            || !VirtualPath.IsCanonical(identity.VirtualPath)
            || FindAuthoringFile(project.FindSource(identity)) is not { } source
            || !AssetFileTypes.Is(source.Path.Name, AssetFileCategory.Script)
            || FindAuthoringFile(project.Find(identity)) is null)
        {
            return null;
        }

        return new(identity, ContentCookAssetKind.Script, source.Path.Mount, CookPaths.Of(project, source.File), source.File, role);
    }

    // A model cooks from the file its record names; a model without a record is the file at its identity.
    private static ProjectAssetLocation? ModelSourceOf(ProjectContext project, AssetPath model)
        => Import.ModelRecordLookup.TryFind(project, model) is { } record
            ? project.FindByFilePath(FileSystemPath.From(record.SourcePath))
            : project.Find(model);

    // The cook reads the files of authoring mounts only; a mount's own folder is not a source.
    private static ProjectAssetLocation? FindAuthoringFile(ProjectAssetLocation? location)
        => location is { MountKind: ProjectMountKind.Authoring, IsMountRoot: false } ? location : null;

    private static bool HasAuthoringMount(ProjectContext project, string name)
        => project.SourceMounts.Any(mount => string.Equals(mount.Name, name, StringComparison.Ordinal));
}
