// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentPipeline.Status;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Compatibility;
using static Oxygen.Editor.ContentPipeline.TestSupport.CookScenario;
using static Oxygen.Editor.ContentPipeline.TestSupport.DependencyScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Import;

[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class TransitiveLibraryTests
{
    private const string Material = "/Art/Materials/Shared.omat";
    private const string Geometry = "/Meshes/Geometry/AuthoredCube.ogeo";
    private const string MaterialFile = "Art/Materials/Shared.omat.json";

    public TestContext TestContext { get; set; } = null!;

    /// <summary>
    /// A library geometry whose material no library holds takes it from the project's source, cooked with the scene, and
    /// the scene follows that source rather than the library's copy.
    /// </summary>
    /// <returns>The asynchronous native resolution regression.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task LibraryGeometryTakesItsMaterialFromTheProject()
    {
        using var library = CreateLibrary();
        using var consumer = new CookWorkspace([new("Content", MountKind.Source, "Content"), new("Art", MountKind.Source, "Art")], EngineContentPak.Installed());
        consumer.WriteMaterial(MaterialFile, "Project shared");
        var compatibility = EditorNativeCompatibilityService.ForCooking();
        var api = new ImportToolContentPipelineApi(new EngineContentPipelineToolLocator(), new CountingSourceRunner(), NullLogger<ImportToolContentPipelineApi>.Instance, compatibility);
        var producer = CreateService(library, api, compatibility: compatibility);
        _ = (await producer.CookAssetAsync(AssetPath.Parse(Geometry), this.TestContext.CancellationToken).ConfigureAwait(false)).IsPublished.Should().BeTrue();
        var context = consumer.ProjectContext.WithCookedLibraries(("Meshes", library.CookedRoot("Meshes")));
        consumer.Activate(context);
        AddGeometryNode(consumer, AssetPath.Parse(Geometry), "Library mesh");
        await consumer.WriteSceneAsync("Content/Scenes/Main.oscene.json").ConfigureAwait(false);
        var service = CreateService(consumer, api, compatibility: compatibility);
        var scene = AssetPath.Parse("/Content/Scenes/Main.oscene");

        var cooked = await service.CookCurrentSceneAsync(scene, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = cooked.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, cooked.Diagnostics.Select(static issue => issue.TechnicalMessage ?? issue.Message)));
        var material = AssetPath.Parse(Material);
        _ = cooked.CookedAssets.Should().Contain(asset => asset.SourceAssetUri == material);
        _ = cooked.InputSnapshot!.CookedDependencies.Should().NotContain(input => input.AssetUri == material);
        _ = (await service.ReadAsync(context, [scene], this.TestContext.CancellationToken).ConfigureAwait(false)).Single().Freshness.Should().Be(AssetCookFreshness.Current);
        WriteMaterialRoughness(library, MaterialFile, 0.93);
        _ = (await producer.CookAssetAsync(material, this.TestContext.CancellationToken).ConfigureAwait(false)).IsPublished.Should().BeTrue();
        _ = (await service.ReadAsync(context, [scene], this.TestContext.CancellationToken).ConfigureAwait(false)).Single().Freshness.Should().Be(AssetCookFreshness.Current);
        WriteMaterialRoughness(consumer, MaterialFile, 0.13);
        _ = (await service.ReadAsync(context, [scene], this.TestContext.CancellationToken).ConfigureAwait(false)).Single().Freshness.Should().Be(AssetCookFreshness.OutOfDate);
    }

    /// <summary>A consuming scene tracks the material library even though its authored reference names only geometry.</summary>
    /// <returns>The asynchronous transitive-library regression.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task CookedGeometryTracksItsSeparateMaterialLibrary()
    {
        using var library = CreateLibrary();
        using var consumer = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var compatibility = EditorNativeCompatibilityService.ForCooking();
        var runner = new CountingSourceRunner();
        var api = new ImportToolContentPipelineApi(new EngineContentPipelineToolLocator(), runner, NullLogger<ImportToolContentPipelineApi>.Instance, compatibility);
        var producer = CreateService(library, api, compatibility: compatibility);
        var exported = await producer.CookAssetAsync(AssetPath.Parse(Geometry), this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = exported.IsPublished.Should().BeTrue();
        var context = consumer.ProjectContext.WithCookedLibraries(
            ("Art", await library.ExportRootAsync("Art", this.TestContext.CancellationToken).ConfigureAwait(false)),
            ("Meshes", library.CookedRoot("Meshes")));
        consumer.Activate(context);
        AddGeometryNode(consumer, AssetPath.Parse(Geometry), "Library mesh");
        await consumer.WriteSceneAsync("Content/Scenes/Main.oscene.json").ConfigureAwait(false);
        var service = CreateService(consumer, api, compatibility: compatibility);
        var scene = AssetPath.Parse("/Content/Scenes/Main.oscene");
        var cooked = await service.CookCurrentSceneAsync(scene, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = cooked.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, cooked.Diagnostics.Select(static issue => issue.TechnicalMessage ?? issue.Message)));

        WriteMaterialRoughness(library, MaterialFile, 0.9);
        _ = (await producer.CookAssetAsync(AssetPath.Parse(Material), this.TestContext.CancellationToken).ConfigureAwait(false)).IsPublished.Should().BeTrue();
        _ = await library.ExportRootAsync("Art", this.TestContext.CancellationToken).ConfigureAwait(false);
        var workers = runner.Count;
        var status = await service.ReadAsync(context, [scene], this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = runner.Count.Should().Be(workers, "ordinary status reads must not start native inspection");
        _ = status.Single().Freshness.Should().NotBe(AssetCookFreshness.Current);
        _ = cooked.InputSnapshot!.CookedDependencies.Select(static input => input.SourceName).Should().Contain("Art");
        _ = (await service.CookCurrentSceneAsync(scene, this.TestContext.CancellationToken).ConfigureAwait(false)).IsPublished.Should().BeTrue();
        _ = (await service.ReadAsync(context, [scene], this.TestContext.CancellationToken).ConfigureAwait(false)).Single().Freshness.Should().Be(AssetCookFreshness.Current);
    }

    // A library project: a geometry in its Meshes mount whose submesh uses a material in its Art mount.
    private static CookWorkspace CreateLibrary()
    {
        var library = new CookWorkspace([new("Content", MountKind.Source, "Content"), new("Meshes", MountKind.Source, "Meshes"), new("Art", MountKind.Source, "Art")], EngineContentPak.Installed());
        library.WriteMaterial(MaterialFile, "Shared");
        WriteAuthoredGeometry(library, withBuffer: false, material: Material, identity: Geometry);
        return library;
    }
}
