// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using System.Text.Json;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.ContentPipeline.Snapshots;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Compatibility;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline;

/// <summary>Owns explicit source retention, model import records and cooking as one visible operation.</summary>
public sealed partial class ContentPipelineService
{
    private readonly DroidNet.Storage.IAtomicFileStore importRecordFiles = files;

    /// <inheritdoc />
    public Task<ContentCookResult> ImportSourceAsync(SceneImportRequest request, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(request);
        var current = request;
        return this.cookCoordinator.RunCookAsync(
            new(CookTargetKind.Asset, ScopeUri: null) { Import = request, OriginContext = request.Project },
            (operation, token) => this.ImportSourceCoreAsync(operation, current, updated => current = updated, token),
            cancellationToken);
    }

    /// <inheritdoc />
    public async Task<IReadOnlyList<ContentCookResult>> ImportSourcesAsync(IReadOnlyList<SceneImportRequest> requests, ImportRunSettings run, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(requests);
        ArgumentNullException.ThrowIfNull(run);
        if (requests.Count == 0 || requests.Any(request => !ReferenceEquals(request.Project, requests[0].Project)))
        {
            throw new ArgumentException("One import run imports at least one model, all of one project.", nameof(requests));
        }

        var results = new List<ContentCookResult>();

        // A model already imported in place keeps its record, which takes the chosen settings; it is imported again.
        var project = requests[0].Project;
        var reimported = requests.Where(static request => request.Replacement is null)
            .Select(request => (Request: request, Record: InPlaceRecord(project, request)))
            .Where(static entry => entry.Record is not null)
            .ToArray();
        SceneImportRequest[] added =
        [
            .. requests.Where(request => request.Replacement is null && !reimported.Any(entry => ReferenceEquals(entry.Request, request)))
                .Select(request => request with { Run = run }),
        ];
        if (added.Length == 1)
        {
            results.Add(await this.ImportSourceAsync(added[0], cancellationToken).ConfigureAwait(false));
        }
        else if (added.Length > 1)
        {
            results.Add(await this.cookCoordinator.RunCookAsync(
                new(CookTargetKind.Changes, ScopeUri: null) { Assets = [.. added.Select(IdentityOf)], OriginContext = project },
                (operation, token) => this.ImportNewSourcesCoreAsync(operation, added, run, token),
                cancellationToken).ConfigureAwait(false));
        }

        foreach (var (request, record) in reimported)
        {
            results.Add(await this.ReimportInPlaceAsync(request, record!, run, cancellationToken).ConfigureAwait(false));
        }

        // A replacement's capture and commit belong to its model alone, so it runs on its own, after the new models.
        foreach (var replacement in requests.Where(static request => request.Replacement is not null))
        {
            results.Add(await this.ImportSourceAsync(replacement with { Run = run }, cancellationToken).ConfigureAwait(false));
        }

        return results;
    }

    /// <inheritdoc />
    public Task<ContentCookResult> ReimportSourceAsync(AssetPath sourceUri, ProjectContext expectedProject, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(sourceUri);
        ArgumentNullException.ThrowIfNull(expectedProject);
        return this.cookCoordinator.RunCookAsync(
            new(CookTargetKind.Asset, sourceUri) { IsReimport = true, OriginContext = expectedProject, CoalescePending = true },
            (operation, token) => ReferenceEquals(operation.Project, expectedProject)
                ? this.ReimportAssetCoreAsync(operation, sourceUri, token)
                : Task.FromResult(CreateFailedCook(operation, CookTargetKind.Asset, new InvalidOperationException("The project changed before reimport started."))),
            cancellationToken);
    }

    /// <inheritdoc />
    public Task<ContentCookResult> ReplaceModelRecordAsync(
        AssetPath sourceUri,
        ReadOnlyMemory<byte> expected,
        ReadOnlyMemory<byte> replacement,
        ProjectContext expectedProject,
        CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(sourceUri);
        ArgumentNullException.ThrowIfNull(expectedProject);
        var before = expected.ToArray();
        var after = replacement.ToArray();
        return this.cookCoordinator.RunCookAsync(
            new(CookTargetKind.Asset, sourceUri) { IsReimport = true, OriginContext = expectedProject },
            async (operation, token) =>
            {
                if (!ReferenceEquals(operation.Project, expectedProject))
                {
                    return CreateFailedCook(operation, CookTargetKind.Asset, new InvalidOperationException("The project changed before the import settings were written."));
                }

                try
                {
                    await this.ReplaceRecordAsync(operation, sourceUri, before, after, token).ConfigureAwait(false);
                    return await this.CookAssetCoreAsync(operation, sourceUri, token).ConfigureAwait(false);
                }
                catch (Exception failure) when (failure is IOException or InvalidDataException or InvalidOperationException or ArgumentException or UnauthorizedAccessException)
                {
                    return CreateFailedCook(operation, CookTargetKind.Asset, failure);
                }
            },
            cancellationToken);
    }

    private static AssetPath IdentityOf(SceneImportRequest request)
        => ImportDestination.IdentityOf(request.Project, request.SourcePath, request.Name, request.DestinationFolder);

    // The record of the model a request names when it already reads the request's source in its mount, which the request
    // imports again, with what can be read of it; null for any other.
    private static ModelImportRecord? InPlaceRecord(ProjectContext project, SceneImportRequest request)
        => ImportDestination.IsMounted(project, request.SourcePath)
            && ModelImportRecords.TryRecover(project, IdentityOf(request)) is { } record
            && FileSystemPath.From(record.SourcePath) == FileSystemPath.From(Path.GetFullPath(request.SourcePath))
                ? record
                : null;

    private async Task<ContentCookResult> ImportSourceCoreAsync(ContentCookOperation operation, SceneImportRequest request, Action<SceneImportRequest> retainRecovery, CancellationToken cancellationToken)
    {
        AssetPath? retainedUri = null;
        try
        {
            if (!ReferenceEquals(operation.Project, request.Project))
            {
                throw new InvalidOperationException("The project changed. Review the import destination again.");
            }

            if (request.Replacement is { } replacement)
            {
                retainedUri = replacement.SourceUri;
                var saved = await this.SaveReplacementSettingsAsync(operation, replacement, request.Settings, cancellationToken).ConfigureAwait(false);
                return await this.CookReplacementAsync(operation, request with { Replacement = saved }, retainRecovery, cancellationToken).ConfigureAwait(false);
            }

            var retained = request.RetainedSource ?? await this.RetainRequestedSourceAsync(operation, request, cancellationToken).ConfigureAwait(false);
            var primary = CookPaths.FileOf(operation.Project, retained.BundleRoot + "/" + retained.PrimaryRelativePath);
            retainedUri = IdentityOf(request);
            var recovery = request with { RetainedSource = retained };
            retainRecovery(recovery);
            CookRunContext.Report(new(Message: "Source retained. Preparing import settings.")
            {
                RecoveryRequest = new(CookTargetKind.Asset, retainedUri) { Import = recovery, OriginContext = operation.Project },
            });
            await this.CreateImportRecordAsync(operation, primary, retainedUri, request, cancellationToken).ConfigureAwait(false);
            CookRunContext.Report(new(Message: "Import settings saved. Cooking retained source.")
            {
                RecoveryRequest = new(CookTargetKind.Asset, retainedUri) { IsReimport = true, OriginContext = operation.Project },
            });
            var cooked = await this.CookImportedSourcesAsync(operation, [retainedUri], request.Run, cancellationToken).ConfigureAwait(false);
            return cooked with { RetainedSourceUri = retainedUri };
        }
        catch (CookInputDiscoveryException failure)
        {
            return new(operation.OperationId, CookTargetKind.Asset, OperationStatus.Failed, failure.Diagnostics, [], Inspection: null, Validation: null) { RetainedSourceUri = retainedUri };
        }
        catch (NativeCompatibilityException failure)
        {
            return new(operation.OperationId, CookTargetKind.Asset, OperationStatus.Failed, failure.Diagnostics, [], Inspection: null, Validation: null) { RetainedSourceUri = retainedUri };
        }
        catch (Exception failure) when (failure is IOException or InvalidDataException or InvalidOperationException or ArgumentException or UnauthorizedAccessException)
        {
            return CreateFailedCook(operation, CookTargetKind.Asset, failure) with { RetainedSourceUri = retainedUri };
        }
    }

    private async Task<RetainedImportSource> RetainRequestedSourceAsync(ContentCookOperation operation, SceneImportRequest request, CancellationToken cancellationToken)
    {
        // A source in a mount is referenced where it is; one from outside is copied, with its bundle, into a folder of the
        // chosen destination.
        var source = Path.GetFullPath(request.SourcePath);
        var recipe = this.manifestBuilder.BuildModelJob(Path.GetFileName(source), [], request.Name, IdentityOf(request));
        var discovery = new SceneImportSourceDiscovery(this.cookCoordinator, this.engineContentPipelineApi);
        if (ImportDestination.IsMounted(operation.Project, source))
        {
            var discovered = await discovery.DiscoverAsync(operation, source, recipe, cancellationToken).ConfigureAwait(false);
            var primary = discovered.Files.Single(file => file.SourcePath == FileSystemPath.From(source));
            var bundleRoot = source[..^primary.CookPath.Replace('/', Path.DirectorySeparatorChar).Length].TrimEnd(Path.DirectorySeparatorChar);
            return new(
                CookPaths.Of(operation.Project, FileSystemPath.From(bundleRoot)),
                discovered.PrimaryRelativePath,
                [.. discovered.Files.Where(static file => file.Kind == Oxygen.Editor.ContentPipeline.Snapshots.CookSnapshotInputKind.File).Select(static file => new RetainedImportSourceFile(file.CookPath, file.DiscoveryHash))]);
        }

        return await new ImportSourceRetention(this.cookCoordinator).RetainAsync(
            operation, request.DestinationFolder, request.Name, token => discovery.DiscoverAsync(operation, source, recipe, token), cancellationToken).ConfigureAwait(false);
    }

    private async Task CreateImportRecordAsync(ContentCookOperation operation, FileSystemPath primary, AssetPath identity, SceneImportRequest request, CancellationToken cancellationToken)
    {
        this.cookCoordinator.VerifyWriter(operation);
        var project = operation.Project;
        if (ModelRecordLookup.TryFind(project, identity) is { } existing)
        {
            // A retry finds the record its first attempt wrote.
            if (FileSystemPath.From(existing.SourcePath) != primary)
            {
                throw new InvalidOperationException($"The model {identity} already imports another source. Use Reimport to keep its existing source and asset identities.");
            }

            return;
        }

        var file = project.Find(identity.WithName(identity.Name + ModelImportSettings.RecordSuffix))
            ?? throw new InvalidDataException($"The model {identity} is outside the project's source mounts.");

        // The settings of a record that cannot be read are lost only when the user agreed to it.
        var baseline = DroidNet.Storage.FileVersion.Missing;
        if (ModelImportRecords.FindUnreadable(project, identity) is { } problem)
        {
            if (!request.ReplacesUnreadableRecord || problem.IsInaccessible)
            {
                throw new ModelRecordUnreadableException(problem);
            }

            baseline = (await this.importRecordFiles.ReadAsync(file.File.FullPath, cancellationToken).ConfigureAwait(false)).Version;
        }

        // A file already at the identity is another asset's, unless it is this model's own source.
        if (project.Find(identity)?.File is { } taken && taken != primary && project.FileSystem.File.Exists(taken.FullPath))
        {
            throw new InvalidOperationException($"'{identity}' is already another file. Choose another name.");
        }

        var source = project.ToFileReference(identity, primary)
            ?? throw new InvalidDataException("The model's source is outside the project's source mounts.");
        var record = ModelImportSettings.Create(identity, source, request.Settings ?? ModelImportSettings.DefaultSettings(request.Name), request.SourceIdentity);
        _ = project.FileSystem.Directory.CreateDirectory(file.File.Parent!.FullPath);
        this.cookCoordinator.VerifyWriter(operation);
        _ = await this.importRecordFiles.WriteAsync(file.File.FullPath, record.ToBytes(), baseline, cancellationToken).ConfigureAwait(false);
    }

    private Task<ContentCookResult> CookImportedSourcesAsync(ContentCookOperation operation, List<AssetPath> sources, ImportRunSettings run, CancellationToken cancellationToken)
        => this.CookCapturedScopesAsync(
            operation,
            () => [.. sources.Select(uri => this.CreateAssetScope(operation.Project, uri, allowImportedSourceChanges: true, isAutomatic: false) with { Run = run })],
            sources.Count == 1 ? CookTargetKind.Asset : CookTargetKind.Changes,
            cancellationToken);

    // Retains each new model and writes its record, then cooks every retained one together. A model that cannot be
    // retained fails alone; the others still import.
    private async Task<ContentCookResult> ImportNewSourcesCoreAsync(ContentCookOperation operation, IReadOnlyList<SceneImportRequest> requests, ImportRunSettings run, CancellationToken cancellationToken)
    {
        var retained = new List<AssetPath>();
        var failures = new List<ContentCookResult>();
        foreach (var request in requests)
        {
            var (uri, failure) = await this.TryRetainNewSourceAsync(operation, request, cancellationToken).ConfigureAwait(false);
            if (uri is not null)
            {
                retained.Add(uri);
            }
            else
            {
                failures.Add(failure!);
            }
        }

        if (retained.Count == 0)
        {
            return MergeProjectResults(operation.OperationId, failures) with { TargetKind = CookTargetKind.Changes };
        }

        CookRunContext.Report(new(Message: "Import settings saved. Cooking retained sources.")
        {
            RecoveryRequest = new(CookTargetKind.Changes, ScopeUri: null) { Assets = [.. retained], IsReimport = true, OriginContext = operation.Project },
        });
        var cooked = await this.CookImportedSourcesAsync(operation, retained, run, cancellationToken).ConfigureAwait(false);
        return failures.Count == 0 ? cooked : MergeProjectResults(operation.OperationId, [cooked, .. failures]) with { TargetKind = CookTargetKind.Changes };
    }

    // Retains one new model and writes its record; returns its identity, or the failure when it cannot.
    private async Task<(AssetPath? Uri, ContentCookResult? Failure)> TryRetainNewSourceAsync(ContentCookOperation operation, SceneImportRequest request, CancellationToken cancellationToken)
    {
        try
        {
            if (!ReferenceEquals(operation.Project, request.Project))
            {
                throw new InvalidOperationException("The project changed. Review the import destination again.");
            }

            var retained = await this.RetainRequestedSourceAsync(operation, request, cancellationToken).ConfigureAwait(false);
            var primary = CookPaths.FileOf(operation.Project, retained.BundleRoot + "/" + retained.PrimaryRelativePath);
            var uri = IdentityOf(request);
            await this.CreateImportRecordAsync(operation, primary, uri, request, cancellationToken).ConfigureAwait(false);
            return (uri, null);
        }
        catch (CookInputDiscoveryException failure)
        {
            return (null, new(operation.OperationId, CookTargetKind.Changes, OperationStatus.Failed, failure.Diagnostics, [], Inspection: null, Validation: null));
        }
        catch (Exception failure) when (failure is IOException or InvalidDataException or InvalidOperationException or ArgumentException or UnauthorizedAccessException)
        {
            return (null, CreateFailedCook(operation, CookTargetKind.Changes, failure));
        }
    }

    // Imports a model already imported in place again: its record takes the chosen settings, then it cooks as a reimport.
    private Task<ContentCookResult> ReimportInPlaceAsync(SceneImportRequest request, ModelImportRecord record, ImportRunSettings run, CancellationToken cancellationToken)
    {
        var project = request.Project;
        var uri = record.Identity;
        return this.cookCoordinator.RunCookAsync(
            new(CookTargetKind.Asset, uri) { IsReimport = true, OriginContext = project },
            async (operation, token) =>
            {
                if (!ReferenceEquals(operation.Project, project))
                {
                    return CreateFailedCook(operation, CookTargetKind.Asset, new InvalidOperationException("The project changed before the import started."));
                }

                try
                {
                    await this.SaveRecordAsync(operation, record, request.Settings, token).ConfigureAwait(false);
                    return await this.CookImportedSourcesAsync(operation, [uri], run, token).ConfigureAwait(false);
                }
                catch (CookInputDiscoveryException failure)
                {
                    return new(operation.OperationId, CookTargetKind.Asset, OperationStatus.Failed, failure.Diagnostics, [], Inspection: null, Validation: null);
                }
                catch (Exception failure) when (failure is IOException or InvalidDataException or InvalidOperationException or ArgumentException or UnauthorizedAccessException)
                {
                    return CreateFailedCook(operation, CookTargetKind.Asset, failure);
                }
            },
            cancellationToken);
    }

    // The replaced model keeps its record, which takes the settings chosen for the replacement before it cooks, as the
    // Model Editor's Save does before its reimport; the cook captures the record as it then is. The record lies beside
    // the model, so the reviewed folder is checked first and is what the save leaves.
    private async Task<SceneImportReplacement> SaveReplacementSettingsAsync(ContentCookOperation operation, SceneImportReplacement replacement, JsonElement? settings, CancellationToken cancellationToken)
    {
        await VerifyReplacementTargetAsync(operation, replacement, cancellationToken).ConfigureAwait(false);
        await this.SaveRecordAsync(operation, replacement.Record, settings, cancellationToken).ConfigureAwait(false);
        return await replacement.AfterRecordSavedAsync(operation.Project, cancellationToken).ConfigureAwait(false);
    }

    // Replaces a model's record when it holds the expected bytes; the replacement must be a valid record of the model.
    private async Task ReplaceRecordAsync(ContentCookOperation operation, AssetPath sourceUri, byte[] expected, byte[] replacement, CancellationToken cancellationToken)
    {
        var record = ModelRecordLookup.TryFind(operation.Project, sourceUri)
            ?? throw new InvalidDataException($"{sourceUri.Name} has no import record. Import it first.");
        _ = ModelImportSettings.Parse(replacement, record.Identity);
        this.cookCoordinator.VerifyWriter(operation);
        var snapshot = await this.importRecordFiles.ReadAsync(record.RecordPath, cancellationToken).ConfigureAwait(false);
        if (!snapshot.Content.AsSpan().SequenceEqual(expected))
        {
            throw new InvalidDataException($"The import settings of {sourceUri.Name} changed since they were read, so they were left as they are.");
        }

        this.cookCoordinator.VerifyWriter(operation);
        _ = await this.importRecordFiles.WriteAsync(record.RecordPath, replacement, snapshot.Version, cancellationToken).ConfigureAwait(false);
    }

    // Writes a record that cannot be read again with everything that can be, before its model is imported again; a readable
    // one, and a model without one, are left as they are.
    private Task RecoverRecordAsync(ContentCookOperation operation, AssetPath model, CancellationToken cancellationToken)
        => ModelImportRecords.FindUnreadable(operation.Project, model) is not { } problem ? Task.CompletedTask
            : problem.Recovered is { } record ? this.SaveRecordAsync(operation, record, settings: null, cancellationToken)
            : throw new ModelRecordUnreadableException(problem);

    // Writes the chosen settings into a model's record, leaving it untouched when they are the same. A record that cannot be
    // read is written again with everything that can be; the import then establishes the rest.
    private async Task SaveRecordAsync(ContentCookOperation operation, ModelImportRecord target, JsonElement? settings, CancellationToken cancellationToken)
    {
        var problem = ModelImportRecords.FindUnreadable(operation.Project, target.Identity);
        if (problem is null && settings is null)
        {
            return;
        }

        this.cookCoordinator.VerifyWriter(operation);
        var snapshot = await this.importRecordFiles.ReadAsync(target.RecordPath, cancellationToken).ConfigureAwait(false);
        var content = snapshot.Content.AsMemory();
        var record = problem is null
            ? ModelImportSettings.Parse(content, target.Identity)
            : ModelImportRecovery.From(content, target.Identity).Settings ?? throw new ModelRecordUnreadableException(problem);
        var updated = (settings is { } chosen ? record with { Settings = chosen.Clone() } : record).ToBytes();
        if (problem is not null || !updated.AsSpan().SequenceEqual(record.ToBytes()))
        {
            this.cookCoordinator.VerifyWriter(operation);
            _ = await this.importRecordFiles.WriteAsync(target.RecordPath, updated, snapshot.Version, cancellationToken).ConfigureAwait(false);
        }

        if (problem is not null)
        {
            CookRunContext.Report(new(Message: $"Wrote the import settings of {target.Identity.Name} again with everything that could be read. {problem.Reason}"));
        }
    }
}
