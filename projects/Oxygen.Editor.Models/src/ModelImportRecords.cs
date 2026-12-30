// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Diagnostics.CodeAnalysis;
using System.IO.Abstractions;
using System.Runtime.CompilerServices;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Assets;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Models;

/// <summary>The model import records of a project, by model identity and by the source they name.</summary>
/// <remarks>
/// A record is found at its identity, which <see cref="TryRead"/> does without listing anything. The few operations that
/// need every record create an index, which lists the project's bound source mounts, own and shared, when it is created,
/// so a new index sees them as they are; callers create one per operation instead of keeping one. A record file is parsed
/// again only when its size or last write time changed. A record that cannot be read, whose name names no model, or whose
/// source's mount is not a bound source mount on this machine, is skipped and listed in <see cref="Problems"/>, so one
/// such record does not hide the others.
/// </remarks>
public sealed class ModelImportRecords
{
    // The parsed record files of each file system, by path. A model's record can be large, and an asset listing looks
    // up the record of every model. A record's source is resolved for each read, through the mount table of its project.
    private static readonly ConditionalWeakTable<IFileSystem, ConcurrentDictionary<string, ParsedRecord>> Parsed = [];

    private readonly ImmutableDictionary<AssetPath, ModelImportRecord> byIdentity;
    private readonly ILookup<string, ModelImportRecord> bySource;

    /// <summary>Initializes a new instance of the <see cref="ModelImportRecords"/> class from the project's records.</summary>
    /// <param name="project">The project: its file system and its mount table.</param>
    public ModelImportRecords(ProjectContext project)
    {
        ArgumentNullException.ThrowIfNull(project);
        var found = ImmutableArray.CreateBuilder<ModelImportRecord>();
        var problems = ImmutableArray.CreateBuilder<ModelImportRecordProblem>();
        foreach (var path in project.SourceMounts.SelectMany(mount => RecordFiles(project.FileSystem, mount.Location!)).Order(StringComparer.OrdinalIgnoreCase))
        {
            var (record, problem) = IdentityOf(project, path) is { } identity
                ? Load(project, path, identity)
                : (null, new ModelImportRecordProblem(path, $"The file '{path}' is named as a model import record, but names no model."));
            if (record is not null)
            {
                found.Add(record);
            }
            else
            {
                problems.Add(problem!);
            }
        }

        this.All = found.ToImmutable();
        this.Problems = problems.ToImmutable();
        this.byIdentity = this.All.ToImmutableDictionary(static record => record.Identity);
        this.bySource = this.All.ToLookup(static record => record.SourcePath, StringComparer.Ordinal);
    }

    /// <summary>Gets every readable record.</summary>
    public IReadOnlyList<ModelImportRecord> All { get; }

    /// <summary>Gets the records that could not be read, each with why.</summary>
    public ImmutableArray<ModelImportRecordProblem> Problems { get; }

    /// <summary>Gets the models whose record cannot be read, each with why. A record that only names a source this machine
    /// has not bound is readable and is not among them.</summary>
    public IEnumerable<ModelImportRecordProblem> UnreadableModels => this.Problems.Where(static problem => problem is { Identity: not null, UnboundSource: null });

    /// <summary>Gets every record whose source is known: the readable ones, and what could be read of the others.</summary>
    public IEnumerable<ModelImportRecord> Known => this.All.Concat(this.Problems.Select(static problem => problem.Recovered).OfType<ModelImportRecord>());

    /// <summary>Reads the record of a model at its identity, without listing the project's mounts.</summary>
    /// <param name="project">The model's project.</param>
    /// <param name="identity">The model's identity, such as <c>/Content/Vehicles/Car.glb</c>.</param>
    /// <returns>The record, or <see langword="null"/> when the model has none, it cannot be read, or its source's mount is
    /// not a bound source mount on this machine. <see cref="FindUnreadable"/> tells a record that cannot be read from
    /// none.</returns>
    public static ModelImportRecord? TryRead(ProjectContext project, AssetPath identity)
        => LoadAt(project, identity).Record;

    /// <summary>Finds why the record of a model cannot be read, without listing the project's mounts.</summary>
    /// <param name="project">The model's project.</param>
    /// <param name="identity">The model's identity.</param>
    /// <returns>The problem, or <see langword="null"/> when the model has no record or a readable one.</returns>
    public static ModelImportRecordProblem? FindUnreadable(ProjectContext project, AssetPath identity)
        => LoadAt(project, identity).Problem is { UnboundSource: null } problem ? problem : null;

    /// <summary>Reads the record of a model, or what can be read of it, without listing the project's mounts.</summary>
    /// <param name="project">The model's project.</param>
    /// <param name="identity">The model's identity.</param>
    /// <returns>The record, or <see langword="null"/> when the model has none or too little of it can be read.</returns>
    public static ModelImportRecord? TryRecover(ProjectContext project, AssetPath identity)
    {
        var (record, problem) = LoadAt(project, identity);
        return record ?? problem?.Recovered;
    }

    /// <summary>Finds the record of a model.</summary>
    /// <param name="identity">The model's identity.</param>
    /// <param name="record">The record, when the model has one.</param>
    /// <returns><see langword="true"/> when it does.</returns>
    public bool TryFind(AssetPath identity, [NotNullWhen(true)] out ModelImportRecord? record)
    {
        ArgumentNullException.ThrowIfNull(identity);
        return this.byIdentity.TryGetValue(identity, out record);
    }

    /// <summary>Gets every record that names a file as its source: a source has any number of records.</summary>
    /// <param name="source">A source file.</param>
    /// <returns>The records. Paths compare with their case: a path that differs only in case names another file, as after
    /// a rename that changes only case.</returns>
    public IReadOnlyList<ModelImportRecord> RecordsNaming(FileSystemPath source)
    {
        ArgumentNullException.ThrowIfNull(source);
        return [.. this.bySource[source.FullPath]];
    }

    // The files named as records below a mount's folder; a dot-named folder is an output folder by rule.
    private static IEnumerable<string> RecordFiles(IFileSystem fileSystem, FileSystemPath root)
    {
        if (!fileSystem.Directory.Exists(root.FullPath))
        {
            return [];
        }

        var options = new EnumerationOptions { RecurseSubdirectories = true, AttributesToSkip = FileAttributes.ReparsePoint, IgnoreInaccessible = true };
        return fileSystem.Directory.EnumerateFiles(root.FullPath, "*" + ModelImportSettings.RecordSuffix, options)
            .Where(path => !FileSystemPath.From(path).GetPathBelow(root).Split('/').Any(static segment => segment.StartsWith('.')));
    }

    private static AssetPath? IdentityOf(ProjectContext project, string path)
        => project.FindByFilePath(FileSystemPath.From(path)) is { Identity: var identity } && AssetFileTypes.Is(identity.Name, AssetFileCategory.Model) ? identity : null;

    private static (ModelImportRecord? Record, ModelImportRecordProblem? Problem) LoadAt(ProjectContext project, AssetPath identity)
    {
        ArgumentNullException.ThrowIfNull(project);
        ArgumentNullException.ThrowIfNull(identity);
        return !identity.IsMount && AssetFileTypes.Is(identity.Name, AssetFileCategory.Model)
            && project.Find(identity.WithName(identity.Name + ModelImportSettings.RecordSuffix)) is { MountKind: ProjectMountKind.Authoring } location
            && project.FileSystem.File.Exists(location.File.FullPath)
                ? Load(project, location.File.FullPath, identity)
                : (null, null);
    }

    // The record of one file, or why it cannot be used. A record whose source the grammar refuses is one a reference check
    // can list, with its code.
    private static (ModelImportRecord? Record, ModelImportRecordProblem? Problem) Load(ProjectContext project, string path, AssetPath identity)
    {
        ParsedRecord parsed;
        try
        {
            parsed = Read(project.FileSystem, path, identity);
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException)
        {
            return (null, new(path, failure.Message) { Identity = identity, IsInaccessible = true });
        }

        ModelImportRecord? record = null;
        if ((parsed.Settings ?? parsed.Recovery?.Settings) is { } settings)
        {
            if (settings.ResolveSource(project) is not { } source)
            {
                return (null, new(path, $"The record names its source '{settings.Source}' in a mount that is not bound on this machine.")
                {
                    Identity = identity,
                    UnboundSource = settings.Source,
                });
            }

            record = new(path, settings, source.FullPath);
        }

        return parsed.Recovery is not { } recovery ? (record, null) : (null, new(path, recovery.Reason)
        {
            Identity = identity,
            Recovered = record,
            KeepsUserChoices = recovery.KeepsUserChoices,
            RefusedSource = parsed.RefusedSource?.Source,
            RefusalCode = parsed.RefusedSource?.Code,
        });
    }

    // The content of one record file, parsed again only when the file changed since it was last parsed, or a project binds
    // its folder under another mount.
    private static ParsedRecord Read(IFileSystem fileSystem, string path, AssetPath identity)
    {
        var parsed = Parsed.GetValue(fileSystem, static _ => new(StringComparer.Ordinal));
        var file = fileSystem.FileInfo.New(path);
        var length = file.Length;
        var written = file.LastWriteTimeUtc;
        if (!parsed.TryGetValue(path, out var known) || known.Length != length || known.Written != written || known.Identity != identity)
        {
            var bytes = fileSystem.File.ReadAllBytes(path);
            try
            {
                known = new(length, written, identity) { Settings = ModelImportSettings.Parse(bytes, identity) };
            }
            catch (Exception failure) when (failure is InvalidDataException or System.Text.Json.JsonException)
            {
                known = new(length, written, identity)
                {
                    Recovery = ModelImportRecovery.From(bytes, identity),
                    RefusedSource = ModelImportSettings.FindRefusedSource(bytes, identity),
                };
            }

            parsed[path] = known;
        }

        return known;
    }

    // A parsed record file, with the size and last write time it had when it was read: its settings, or what could be read
    // of them.
    private sealed record ParsedRecord(long Length, DateTime Written, AssetPath Identity)
    {
        public ModelImportSettings? Settings { get; init; }

        public ModelImportRecovery? Recovery { get; init; }

        public (string Source, string Code)? RefusedSource { get; init; }
    }
}
