// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using AwesomeAssertions;
using Oxygen.Editor.ContentPipeline.Incremental;
using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.ContentPipeline.Snapshots;
using Oxygen.Editor.ContentPipeline.Testing;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Models;
using Oxygen.Editor.Models.Testing;
using Oxygen.Managed.Core;
using static Oxygen.Editor.ContentPipeline.TestSupport.PublicationScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Publication;

[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class ProducedSourceMetadataTests
{
    public TestContext TestContext { get; set; } = null!;

    /// <summary>Later authored settings changes do not corrupt immutable publication metadata.</summary>
    /// <returns>The asynchronous publication regression.</returns>
    [TestMethod]
    public async Task ProducedSettingsCommitWithoutRewritingConsumedSnapshot()
    {
        using var project = new PublicationProject(hadPrevious: true);
        var staging = await project.StageAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var stagingLifetime = staging.ConfigureAwait(false);
        var update = await this.CreateSourceUpdateAsync(project, "Model").ConfigureAwait(false);
        var captured = Path.Combine(project.Root, ".build/cook", project.Operation.OperationId.ToString("N"), "inputs", update.RelativePath);
        _ = Directory.CreateDirectory(Path.GetDirectoryName(captured)!);
        await File.WriteAllBytesAsync(captured, update.Before, this.TestContext.CancellationToken).ConfigureAwait(false);
        var transaction = await project.PrepareAsync(staging, this.TestContext.CancellationToken, producedSourceFiles: [update]).ConfigureAwait(false);
        using var accepted = await transaction.PublishAsync(preview: null, project.Baseline, static () => { }, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = (await File.ReadAllBytesAsync(captured, this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(update.Before);
        _ = (await File.ReadAllBytesAsync(Path.Combine(project.Root, update.RelativePath), this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(update.After);
        await File.WriteAllTextAsync(Path.Combine(project.Root, update.RelativePath), "later authored change", this.TestContext.CancellationToken).ConfigureAwait(false);
        using var writer = await CookOutputLease.AcquireWriteAsync(FileSystemPath.From(project.Root), this.TestContext.CancellationToken).ConfigureAwait(false);
        var loaded = await CookPublicationTransaction.LoadAsync(project.Context, project.Operation.OperationId, project.Files, project.Manager, writer, this.TestContext.CancellationToken).ConfigureAwait(false);
        using var selection = await CookPublicationReadLease.OpenUnderGateAsync(project.Context, project.Files, writer, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = selection.PublicationId.Should().Be(project.Operation.OperationId);
        project.AssertNew();
    }

    /// <summary>Explicit replacement installs the produced record apart from the bundle: the record lives outside it.</summary>
    /// <returns>The asynchronous replacement regression.</returns>
    [TestMethod]
    public async Task ProducedSettingsAreCommittedApartFromExplicitBundleReplacement()
    {
        using var project = new PublicationProject(hadPrevious: true);
        var staging = await project.StageAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var stagingLifetime = staging.ConfigureAwait(false);
        var update = await this.CreateSourceUpdateAsync(project, "Model").ConfigureAwait(false);
        var published = Path.Combine(project.Root, SourceBundle);
        _ = Directory.CreateDirectory(published);
        await File.WriteAllTextAsync(Path.Combine(published, "model.gltf"), "source", this.TestContext.CancellationToken).ConfigureAwait(false);
        var captured = Path.Combine(project.Root, ".build/cook", project.Operation.OperationId.ToString("N"), "inputs", CookPaths.StoragePathOf(SourceBundleRoot));
        var before = await CookRootImage.CaptureAsync(published, captured, this.TestContext.CancellationToken).ConfigureAwait(false);
        var transaction = await project.PrepareAsync(
            staging,
            this.TestContext.CancellationToken,
            sourceReplacement: new(SourceBundleRoot, before),
            producedSourceFiles: [update]).ConfigureAwait(false);
        using var accepted = await transaction.PublishAsync(preview: null, project.Baseline, static () => { }, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = (await File.ReadAllBytesAsync(Path.Combine(project.Root, update.RelativePath), this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(update.After);
        _ = Directory.EnumerateFiles(published, "*", SearchOption.AllDirectories).Select(Path.GetFileName).Should().BeEquivalentTo(["model.gltf", "model.gltf" + ModelImportSettings.RecordSuffix], "the record lies beside its model and is committed as a produced file, not with the replacement");
        _ = Directory.EnumerateFiles(captured, "*", SearchOption.AllDirectories).Select(Path.GetFileName).Should().BeEquivalentTo(["model.gltf", "model.gltf" + ModelImportSettings.RecordSuffix], "the replacement captures the bundle folder as it was, and the record installed after it holds the update");
        project.AssertNew();
    }

    /// <summary>A source edit after preparation is preserved rather than overwritten by stale native metadata.</summary>
    /// <returns>The asynchronous conflict regression.</returns>
    [TestMethod]
    public async Task ProducedSettingsRejectAnExternalEditBeforeInstallation()
    {
        using var project = new PublicationProject(hadPrevious: true);
        var staging = await project.StageAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var stagingLifetime = staging.ConfigureAwait(false);
        var update = await this.CreateSourceUpdateAsync(project, "Model").ConfigureAwait(false);
        var transaction = await project.PrepareAsync(staging, this.TestContext.CancellationToken, producedSourceFiles: [update]).ConfigureAwait(false);
        var path = Path.Combine(project.Root, update.RelativePath);
        await File.WriteAllTextAsync(path, "external edit", this.TestContext.CancellationToken).ConfigureAwait(false);
        Func<Task> publish = () => transaction.PublishAsync(preview: null, project.Baseline, static () => { }, this.TestContext.CancellationToken);
        _ = await publish.Should().ThrowAsync<DroidNet.Storage.StorageWriteConflictException>().ConfigureAwait(false);
        _ = (await File.ReadAllTextAsync(path, this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Be("external edit");
        project.AssertOld();
    }

    /// <summary>File updates and cooked directories restore together after partial source publication.</summary>
    /// <param name="persisted">Whether recovery reopens an interrupted on-disk transaction.</param>
    /// <param name="projectOwned">Whether the source is directly authored outside a copied model bundle.</param>
    /// <returns>The asynchronous recovery regression.</returns>
    [TestMethod]
    [DataRow(false, false)]
    [DataRow(true, false)]
    [DataRow(false, true)]
    [DataRow(true, true)]
    public async Task ProducedSettingsRollbackAcrossMultipleSources(bool persisted, bool projectOwned)
    {
        using var project = new PublicationProject(hadPrevious: true);
        var staging = await project.StageAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var stagingLifetime = staging.ConfigureAwait(false);
        var first = await this.CreateSourceUpdateAsync(project, "First", projectOwned).ConfigureAwait(false);
        var second = await this.CreateSourceUpdateAsync(project, "Second", projectOwned).ConfigureAwait(false);
        var replica = Directory.CreateTempSubdirectory("oxygen-source-metadata-recovery-");
        try
        {
            var transaction = await project.PrepareAsync(
                staging,
                this.TestContext.CancellationToken,
                async boundary =>
                {
                    if (string.Equals(boundary, "SourceFile:" + first.RelativePath, StringComparison.Ordinal))
                    {
                        if (persisted)
                        {
                            await CopyPersistedStateAsync(project.Root, replica.FullName, this.TestContext.CancellationToken).ConfigureAwait(false);
                        }

                        throw new IOException("Injected source metadata interruption");
                    }
                },
                producedSourceFiles: [first, second]).ConfigureAwait(false);
            Func<Task> publish = () => transaction.PublishAsync(preview: null, project.Baseline, static () => { }, this.TestContext.CancellationToken);
            _ = await publish.Should().ThrowAsync<IOException>().ConfigureAwait(false);
            project.AssertOld();
            foreach (var update in new[] { first, second })
            {
                _ = (await File.ReadAllBytesAsync(Path.Combine(project.Root, update.RelativePath), this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(update.Before);
            }

            if (persisted)
            {
                using var writer = await CookOutputLease.AcquireWriteAsync(FileSystemPath.From(replica.FullName), this.TestContext.CancellationToken).ConfigureAwait(false);
                var loaded = await CookPublicationTransaction.LoadAsync(project.ReopenAt(replica.FullName), project.Operation.OperationId, project.Files, project.Manager, writer, this.TestContext.CancellationToken).ConfigureAwait(false);
                await loaded.RecoverAsync(writer).ConfigureAwait(false);
                foreach (var update in new[] { first, second })
                {
                    _ = (await File.ReadAllBytesAsync(Path.Combine(replica.FullName, update.RelativePath), this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(update.Before);
                }
            }
        }
        finally
        {
            replica.Delete(recursive: true);
        }
    }

    /// <summary>The accepted source state reuses output while consumed fingerprint evidence remains unchanged.</summary>
    /// <returns>The asynchronous planner regression.</returns>
    [TestMethod]
    public async Task PublishedProvenanceDoesNotCausePerpetualRecooking()
    {
        using var project = new PublicationProject(hadPrevious: true);
        var update = await this.CreateSourceUpdateAsync(project, "Model").ConfigureAwait(false);
        var uri = AssetPath.Parse("/Content/Models/Model/model.gltf");
        var input = new ContentCookInput(
            uri,
            ContentCookAssetKind.ForeignSource,
            "Content",
            "Content/Models/Model/model.gltf",
            FileSystemPath.From(Path.Combine(project.Root, "Content/Models/Model/model.gltf")),
            ContentCookInputRole.Primary);
        ImmutableArray<CookSnapshotInput> consumed = [new(AssetUri: null, FileSystemPath.From(Path.Combine(project.Root, update.RelativePath)), update.RelativePath, update.BeforeHash)];
        var graph = new CookDependencyGraph(
            [input],
            consumed,
            ImmutableDictionary<AssetPath,
            ImmutableArray<AssetPath>>.Empty.Add(uri, []),
            ImmutableDictionary<AssetPath,
            ImmutableArray<string>>.Empty.Add(uri, [update.RelativePath]),
            [],
            []);
        var accepted = CookProducedSourceFile.ExpectedInputs(consumed, [update]);
        var beforeFingerprint = CookIncrementalPlanner.Fingerprint(input, consumed, graph, ImporterRevisionsFixture.Current);
        var reuseFingerprint = CookIncrementalPlanner.Fingerprint(input, accepted, graph, ImporterRevisionsFixture.Current);
        var output = new ContentCookedAsset(uri, AssetPath.Parse("/Content/Geometry/Model.ogeo"), ContentCookAssetKind.Geometry, "Content", "/Content/Geometry/Model.ogeo")
        {
            DescriptorRelativePath = "Geometry/Model.ogeo",
        };
        var rootPath = Path.Combine(project.Root, ".cooked", "generations", Guid.NewGuid().ToString("N"));
        var path = Path.Combine(rootPath, "Geometry", "Model.ogeo");
        _ = Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        await File.WriteAllTextAsync(path, "geometry", this.TestContext.CancellationToken).ConfigureAwait(false);
        var product = new CookProvenance.Product(uri, beforeFingerprint, [], [new(output, "Content")]) { ReuseFingerprint = reuseFingerprint };
        Oxygen.Testing.NativeInventoryFixture.WriteIndex(rootPath, [new(output.VirtualPath, output.Kind) { DescriptorRelativePath = "Geometry/Model.ogeo" }]);
        var inventory = Oxygen.Testing.NativeInventoryFixture.Read(rootPath);
        var root = new CookProvenance.Root("Content", inventory.SourceKey, inventory.IndexSha256);
        var previous = new CookProvenance(project.Context.ProjectId, [root], [product]);
        var verified = ImmutableDictionary<string, global::Oxygen.Editor.ContentPipeline.Inspection.CookedInventoryReport>.Empty.Add("Content", inventory);
        var plan = CookIncrementalPlanner.CreatePlan(accepted, graph, previous, verified, ImporterRevisionsFixture.Current);
        _ = plan.Reusable.Keys.Should().Contain(uri);
        _ = product.Fingerprint.Should().Be(beforeFingerprint).And.NotBe(reuseFingerprint);
        _ = consumed.Single().DiscoveryHash.Should().Be(update.BeforeHash);
        var changed = accepted.SetItem(0, accepted[0] with { DiscoveryHash = new string('F', 64) });
        var edited = CookIncrementalPlanner.CreatePlan(changed, graph, previous, verified, ImporterRevisionsFixture.Current);
        _ = edited.Reusable.Should().BeEmpty();
    }

    /// <summary>
    /// A product cooked by another revision of its importer is cooked again, though none of its inputs changed: the
    /// importer's output changed while every cooked format stayed the same.
    /// </summary>
    /// <returns>The asynchronous planner regression.</returns>
    [TestMethod]
    public async Task ImporterRevisionChangeCooksTheProductAgain()
    {
        using var project = new PublicationProject(hadPrevious: true);
        var update = await this.CreateSourceUpdateAsync(project, "Model").ConfigureAwait(false);
        var uri = AssetPath.Parse("/Content/Models/Model/model.gltf");
        var input = new ContentCookInput(
            uri,
            ContentCookAssetKind.ForeignSource,
            "Content",
            "Content/Models/Model/model.gltf",
            FileSystemPath.From(Path.Combine(project.Root, "Content/Models/Model/model.gltf")),
            ContentCookInputRole.Primary);
        ImmutableArray<CookSnapshotInput> files = [new(AssetUri: null, FileSystemPath.From(Path.Combine(project.Root, update.RelativePath)), update.RelativePath, update.BeforeHash)];
        var graph = new CookDependencyGraph(
            [input],
            files,
            ImmutableDictionary<AssetPath, ImmutableArray<AssetPath>>.Empty.Add(uri, []),
            ImmutableDictionary<AssetPath, ImmutableArray<string>>.Empty.Add(uri, [update.RelativePath]),
            [],
            []);
        var revised = new ImporterRevisions(ImporterRevisionsFixture.Current.Revisions.SetItem("gltf", 2));
        var otherImporter = new ImporterRevisions(ImporterRevisionsFixture.Current.Revisions.SetItem("fbx", 2));

        var cooked = CookIncrementalPlanner.Fingerprint(input, files, graph, ImporterRevisionsFixture.Current);

        _ = CookIncrementalPlanner.Fingerprint(input, files, graph, revised).Should().NotBe(cooked);
        _ = CookIncrementalPlanner.Fingerprint(input, files, graph, otherImporter).Should().Be(cooked, "a glTF model does not depend on the FBX importer");
    }

    private async Task<CookProducedSourceFile> CreateSourceUpdateAsync(PublicationProject project, string bundle, bool projectOwned = false)
    {
        var identity = projectOwned ? "/Content/Models/" + bundle + ".gltf" : "/Content/Models/" + bundle + "/model.gltf";
        var record = ModelRecords.Create(identity, identity, ModelImportSettings.DefaultSettings(bundle));
        var established = new ModelImportUpdate("source"u8.ToArray())
            .Geometry(Guid.Parse("10000000-0000-0000-0000-000000000001"), "mesh0", (Guid.Parse("20000000-0000-0000-0000-000000000001"), "Surface", Guid.Parse("30000000-0000-0000-0000-000000000001")))
            .Node("Body", Guid.Parse("40000000-0000-0000-0000-000000000001"))
            .Element;
        var recordPath = ModelRecords.PathOf(project.Context, identity);
        var relative = Path.GetRelativePath(project.Root, recordPath).Replace('\\', '/');
        var update = new CookProducedSourceFile(relative, record.ToBytes(), record.WithImportUpdate(established).ToBytes());
        _ = Directory.CreateDirectory(Path.GetDirectoryName(recordPath)!);
        await File.WriteAllBytesAsync(recordPath, update.Before, this.TestContext.CancellationToken).ConfigureAwait(false);
        return update;
    }
}
