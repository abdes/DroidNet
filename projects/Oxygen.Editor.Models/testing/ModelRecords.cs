// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using System.Text.Json.Nodes;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Models.Testing;

/// <summary>
/// The one writer of model import records in the editor's tests.
/// </summary>
/// <remarks>
/// A test names the model's identity and the identity of its source file; where the record lives and how it spells its
/// source are the contract's, decided here, so a change of the record contract changes this class, not the tests.
/// </remarks>
public static class ModelRecords
{
    private static readonly JsonElement EmptySettings = JsonSerializer.SerializeToElement(new Dictionary<string, string>());

    /// <summary>Gets the path of the record of the model <paramref name="identity"/> in <paramref name="project"/>.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="identity">The model's identity, such as <c>/Content/Vehicles/Car.glb</c>.</param>
    /// <returns>The record's file path.</returns>
    public static string PathOf(ProjectContext project, string identity)
    {
        ArgumentNullException.ThrowIfNull(project);
        return project.Find(AssetPath.Parse(identity + ModelImportSettings.RecordSuffix))!.File.FullPath;
    }

    /// <summary>Gets the text a record of the model <paramref name="identity"/> writes to name its source <paramref name="source"/>.</summary>
    /// <param name="identity">The model's identity.</param>
    /// <param name="source">The source file's mount path, such as <c>/Content/Vehicles/Car.glb</c>.</param>
    /// <returns>The file reference from the record: relative in its mount, the mount path from another.</returns>
    public static string SpellSource(string identity, string source)
    {
        ArgumentNullException.ThrowIfNull(identity);
        ArgumentNullException.ThrowIfNull(source);
        return AssetPath.Parse(source).ToReference(AssetPath.Parse(identity));
    }

    /// <summary>Creates the record of a model without writing it.</summary>
    /// <param name="identity">The model's identity.</param>
    /// <param name="source">The source file's mount path.</param>
    /// <param name="settings">The import settings; empty when omitted.</param>
    /// <param name="sourceIdentity">The record's source identity; a new one when omitted.</param>
    /// <returns>The record.</returns>
    public static ModelImportSettings Create(string identity, string source, JsonElement? settings = null, Guid? sourceIdentity = null)
        => ModelImportSettings.Create(AssetPath.Parse(identity), SpellSource(identity, source), settings ?? EmptySettings, sourceIdentity);

    /// <summary>Writes the record of a model, creating its folders.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="identity">The model's identity.</param>
    /// <param name="source">The source file's mount path.</param>
    /// <param name="settings">The import settings; empty when omitted.</param>
    /// <param name="sourceIdentity">The record's source identity; a new one when omitted.</param>
    /// <returns>The record, as written.</returns>
    public static ModelImportSettings Write(ProjectContext project, string identity, string source, JsonElement? settings = null, Guid? sourceIdentity = null)
    {
        var record = Create(identity, source, settings, sourceIdentity);
        _ = Write(project, record);
        return record;
    }

    /// <summary>Writes <paramref name="record"/> at the place of its model, creating its folders.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="record">The record.</param>
    /// <returns>The record's file path.</returns>
    public static string Write(ProjectContext project, ModelImportSettings record)
    {
        ArgumentNullException.ThrowIfNull(project);
        ArgumentNullException.ThrowIfNull(record);
        var path = PathOf(project, record.Identity.VirtualPath);
        _ = project.FileSystem.Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        project.FileSystem.File.WriteAllBytes(path, record.ToBytes());
        return path;
    }

    /// <summary>Writes <paramref name="record"/> with its surface provenance in the format before the current one, so that
    /// the file is not a valid record though every other part of it is.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="record">The record.</param>
    /// <returns>The record's file path.</returns>
    public static string WriteOutdated(ProjectContext project, ModelImportSettings record)
    {
        ArgumentNullException.ThrowIfNull(project);
        var path = Write(project, record);
        var root = JsonNode.Parse(record.ToBytes())!;
        root["surface_provenance"]!["schema_version"] = ModelImportSettings.SurfaceProvenanceVersion - 1;
        project.FileSystem.File.WriteAllText(path, root.ToJsonString());
        return path;
    }

    /// <summary>Writes a file that is not JSON in place of the record of the model <paramref name="identity"/>, creating its
    /// folders.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="identity">The model's identity.</param>
    /// <returns>The record's file path.</returns>
    public static string WriteDamaged(ProjectContext project, string identity)
    {
        var path = PathOf(project, identity);
        _ = project.FileSystem.Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        project.FileSystem.File.WriteAllText(path, "{");
        return path;
    }

    /// <summary>Reads the record of the model <paramref name="identity"/> from its place.</summary>
    /// <param name="project">The project that holds the record.</param>
    /// <param name="identity">The model's identity.</param>
    /// <returns>The record, as its file holds it.</returns>
    public static ModelImportSettings Read(ProjectContext project, string identity)
    {
        ArgumentNullException.ThrowIfNull(project);
        return ModelImportSettings.Parse(project.FileSystem.File.ReadAllBytes(PathOf(project, identity)), AssetPath.Parse(identity));
    }
}
