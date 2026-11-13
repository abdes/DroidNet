// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Authoring.Materials;
using Oxygen.Managed.Assets.Persistence.LooseCooked;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;
using Testably.Abstractions;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Cooking;

[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
internal sealed partial class MaterialCookTests
{
    public TestContext TestContext { get; set; } = null!;

    /// <summary>Verifies the workflow can import Build And Verify Loose Cooked Output.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_ShouldImportBuildAndVerifyLooseCookedOutput()
    {
        using var workspace = new MaterialWorkspace();
        var source = Path.Combine(workspace.Root, "Content", "Materials", "Wood.omat.json");
        await WriteMaterialAsync(source, CreateMaterial("Wood", metallicFactor: 0.0f, roughnessFactor: 0.7f)).ConfigureAwait(false);

        var service = CreateService(workspace);
        var result = await service.CookMaterialAsync(
            new MaterialCookRequest(
                AssetPath.Parse("/Content/Materials/Wood.omat"),
                FileSystemPath.From(workspace.Root),
                FileSystemPath.From(Path.Combine(workspace.Root, "Content", "Materials", "Wood.omat.json"))),
            CancellationToken.None).ConfigureAwait(false);

        _ = result.State.Should().Be(MaterialCookState.Cooked);
        _ = result.Cook.Should().NotBeNull();
        _ = result.Cook!.InputSnapshot.Should().NotBeNull();
        _ = result.Cook.InputsAreCurrent.Should().BeTrue();
        _ = workspace.CookCoordinator.Runs.Should().ContainSingle();
        _ = result.OperationId.Should().Be(workspace.CookCoordinator.Runs.Single().OperationId);
        _ = result.CookedMaterialUri.Should().Be(AssetPath.Parse("/Content/Materials/Wood.omat"));
        _ = File.Exists(workspace.CookedDescriptor("/Content/Materials/Wood.omat")).Should().BeTrue();

        var indexPath = Path.Combine(workspace.CookedRoot, "container.index.bin");
        _ = File.Exists(indexPath).Should().BeTrue();
        var index = File.OpenRead(indexPath);
        await using var indexLifetime = index.ConfigureAwait(false);
        var document = LooseCookedIndex.Read(index);
        _ = document.Assets.Should().ContainSingle(asset => string.Equals(asset.VirtualPath, "/Content/Materials/Wood.omat", StringComparison.Ordinal));
        var asset = document.Assets.Single(asset => string.Equals(asset.VirtualPath, "/Content/Materials/Wood.omat", StringComparison.Ordinal));
        var cookedPath = workspace.CookedDescriptor("/Content/Materials/Wood.omat");
        _ = asset.DescriptorSize.Should().Be((ulong)new FileInfo(cookedPath).Length);
    }

    /// <summary>Verifies the workflow can keep Single Virtual Path Mapping And Refresh Descriptor.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_WhenRecooked_ShouldKeepSingleVirtualPathMappingAndRefreshDescriptor()
    {
        using var workspace = new MaterialWorkspace();
        var source = Path.Combine(workspace.Root, "Content", "Materials", "Wood.omat.json");
        await WriteMaterialAsync(source, CreateMaterial("Wood", metallicFactor: 0.1f, roughnessFactor: 0.7f)).ConfigureAwait(false);

        var service = CreateService(workspace);
        var request = new MaterialCookRequest(
            AssetPath.Parse("/Content/Materials/Wood.omat"),
            FileSystemPath.From(workspace.Root),
            FileSystemPath.From(Path.Combine(workspace.Root, "Content", "Materials", "Wood.omat.json")));

        var first = await service.CookMaterialAsync(request, CancellationToken.None).ConfigureAwait(false);
        var descriptorPath = workspace.CookedDescriptor("/Content/Materials/Wood.omat");
        var originalBytes = await File.ReadAllBytesAsync(descriptorPath, CancellationToken.None).ConfigureAwait(false);
        await WriteMaterialAsync(source, CreateMaterial("Wood", metallicFactor: 0.8f, roughnessFactor: 0.2f)).ConfigureAwait(false);
        var second = await service.CookMaterialAsync(request, CancellationToken.None).ConfigureAwait(false);

        _ = first.State.Should().Be(MaterialCookState.Cooked);
        _ = second.State.Should().Be(MaterialCookState.Cooked);

        var indexPath = Path.Combine(workspace.CookedRoot, "container.index.bin");
        var index = File.OpenRead(indexPath);
        await using var indexLifetime = index.ConfigureAwait(false);
        var document = LooseCookedIndex.Read(index);
        _ = document.Assets
            .Where(static asset => string.Equals(asset.VirtualPath, "/Content/Materials/Wood.omat", StringComparison.Ordinal))
            .Should()
            .ContainSingle();

        var cookedBytes = await File.ReadAllBytesAsync(workspace.CookedDescriptor("/Content/Materials/Wood.omat"), CancellationToken.None).ConfigureAwait(false);
        _ = cookedBytes.Should().NotEqual(originalBytes);
        _ = document.Assets.Single().DescriptorSha256.Span.ToArray().Should().Equal(System.Security.Cryptography.SHA256.HashData(cookedBytes));
    }

    /// <summary>Verifies the workflow can write Under Mount Cooked Root.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_WhenMountNameDiffersFromFolder_ShouldWriteUnderMountCookedRoot()
    {
        using var workspace = new MaterialWorkspace("Authoring");
        var source = Path.Combine(workspace.Root, "Authoring", "Materials", "Gold.omat.json");
        await WriteMaterialAsync(source, CreateMaterial("Gold", metallicFactor: 1.0f, roughnessFactor: 0.25f)).ConfigureAwait(false);

        var service = CreateService(workspace);
        var result = await service.CookMaterialAsync(
            new MaterialCookRequest(
                AssetPath.Parse("/Content/Materials/Gold.omat"),
                FileSystemPath.From(workspace.Root),
                FileSystemPath.From(Path.Combine(workspace.Root, "Authoring", "Materials", "Gold.omat.json"))),
            CancellationToken.None).ConfigureAwait(false);

        _ = result.State.Should().Be(MaterialCookState.Cooked);
        _ = result.CookedMaterialUri.Should().Be(AssetPath.Parse("/Content/Materials/Gold.omat"));
        _ = File.Exists(workspace.CookedDescriptor("/Content/Materials/Gold.omat")).Should().BeTrue();
        _ = workspace.CookedRoot.Should().Contain(Path.Combine(".cooked", "generations"));
    }

    /// <summary>A slot's sampling and the grid the editor writes reach the cooked record.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_ShouldCookTheSlotSamplingAndGridItWrites()
    {
        // The record's layout, which the engine's PakFormatLayout_render_test pins.
        const int SamplingOffset = 173;
        const int MinorThicknessOffset = 497;
        const int AddressUOffset = SamplingOffset + (5 * sizeof(float)) + 1;

        using var workspace = new MaterialWorkspace();
        var textureDirectory = Path.Combine(workspace.Root, "Content", "Textures");
        Directory.CreateDirectory(textureDirectory);
        byte[] image = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 255, 0, 0, 255];
        await File.WriteAllBytesAsync(Path.Combine(textureDirectory, "Surface.tga"), image, this.TestContext.CancellationToken).ConfigureAwait(false);
        await File.WriteAllBytesAsync(Path.Combine(textureDirectory, "Surface.otex.json"), SurfaceTexture().Bytes, this.TestContext.CancellationToken).ConfigureAwait(false);
        var surface = AssetPath.Parse("/Content/Textures/Surface.otex");
        var material = CreateMaterial("Sampled", metallicFactor: 0.0f, roughnessFactor: 0.6f)
            .WithTextureBinding("base_color", new MaterialTextureBinding(surface)
            {
                UvTransform = new MaterialUvTransform(new System.Numerics.Vector2(4, 2), System.Numerics.Vector2.Zero, 0.0f),
                Sampler = new MaterialTextureSampler { AddressU = MaterialTextureAddress.Clamp },
            }) with { ProceduralGrid = new MaterialProceduralGrid() };
        var path = Path.Combine(workspace.Root, "Content", "Materials", "Sampled.omat.json");
        await WriteMaterialAsync(path, material).ConfigureAwait(false);

        var result = await CreateService(workspace).CookMaterialAsync(
            new MaterialCookRequest(AssetPath.Parse("/Content/Materials/Sampled.omat"), FileSystemPath.From(workspace.Root), FileSystemPath.From(path)),
            this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.State.Should().Be(MaterialCookState.Cooked, result.ToString());

        var cookedPath = workspace.CookedDescriptor("/Content/Materials/Sampled.omat");
        var cooked = await File.ReadAllBytesAsync(cookedPath, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = BitConverter.ToSingle(cooked, SamplingOffset).Should().Be(4.0f);
        _ = BitConverter.ToSingle(cooked, SamplingOffset + sizeof(float)).Should().Be(2.0f);
        _ = cooked[AddressUOffset].Should().Be(2, "Clamp is the engine's third address mode");
        _ = BitConverter.ToSingle(cooked, MinorThicknessOffset).Should().Be(0.02f, "an empty grid takes the engine's default");
    }

    /// <summary>Changing a referenced texture image recooks the texture and retains the material in the cook result.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_WhenReferencedImageChanges_ShouldRecookTextureAndRetainMaterial()
    {
        using var workspace = new MaterialWorkspace();
        var textureDirectory = Path.Combine(workspace.Root, "Content", "Textures");
        Directory.CreateDirectory(textureDirectory);
        var imagePath = Path.Combine(textureDirectory, "Surface.tga");
        byte[] firstImage = [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 255, 0, 0, 255];
        await File.WriteAllBytesAsync(imagePath, firstImage, this.TestContext.CancellationToken).ConfigureAwait(false);
        await File.WriteAllBytesAsync(Path.Combine(textureDirectory, "Surface.otex.json"), SurfaceTexture().Bytes, this.TestContext.CancellationToken).ConfigureAwait(false);
        var materialPath = Path.Combine(workspace.Root, "Content", "Materials", "Textured.omat.json");
        await WriteMaterialAsync(materialPath, CreateMaterial("Textured", metallicFactor: 0.0f, roughnessFactor: 0.6f)
            .WithTextureReference("base_color", AssetPath.Parse("/Content/Textures/Surface.otex"))).ConfigureAwait(false);
        var service = CreateService(workspace);
        var request = new MaterialCookRequest(
            AssetPath.Parse("/Content/Materials/Textured.omat"),
            FileSystemPath.From(workspace.Root),
            FileSystemPath.From(Path.Combine(workspace.Root, "Content", "Materials", "Textured.omat.json")));

        var first = await service.CookMaterialAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);
        var firstTextureInput = first.Cook!.InputSnapshot!.Inputs.Single(input => string.Equals(input.CookPath, "/Content/Textures/Surface.tga", StringComparison.Ordinal));
        firstImage[^2] = 255;
        await File.WriteAllBytesAsync(imagePath, firstImage, this.TestContext.CancellationToken).ConfigureAwait(false);
        var second = await service.CookMaterialAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);
        var secondTextureInput = second.Cook!.InputSnapshot!.Inputs.Single(input => string.Equals(input.CookPath, "/Content/Textures/Surface.tga", StringComparison.Ordinal));

        _ = first.State.Should().Be(MaterialCookState.Cooked);
        _ = second.State.Should().Be(MaterialCookState.Cooked);
        _ = secondTextureInput.DiscoveryHash.Should().NotBe(firstTextureInput.DiscoveryHash);
        _ = second.Cook.CookedAssets.Should().Contain(asset => asset.Kind == ContentCookAssetKind.Texture
            && asset.SourceAssetUri == AssetPath.Parse("/Content/Textures/Surface.otex"));
        _ = second.Cook.CookedAssets.Concat(second.Cook.ReusedAssets).Should().Contain(asset => asset.Kind == ContentCookAssetKind.Material
            && asset.SourceAssetUri == request.Material);
    }

    /// <summary>Missing texture descriptors report the owning material and schema channel.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_WhenTextureDescriptorIsMissing_ShouldReportMaterialAndChannel()
    {
        using var workspace = new MaterialWorkspace();
        var materialPath = Path.Combine(workspace.Root, "Content", "Materials", "Broken.omat.json");
        await WriteMaterialAsync(materialPath, CreateMaterial("Broken", metallicFactor: 0.0f, roughnessFactor: 0.5f)
            .WithTextureReference("base_color", AssetPath.Parse("/Content/Textures/Missing.otex"))).ConfigureAwait(false);
        var service = CreateService(workspace);

        var result = await service.CookMaterialAsync(
            new MaterialCookRequest(
                AssetPath.Parse("/Content/Materials/Broken.omat"),
                FileSystemPath.From(workspace.Root),
                FileSystemPath.From(Path.Combine(workspace.Root, "Content", "Materials", "Broken.omat.json"))),
            this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.State.Should().Be(MaterialCookState.Failed);
        _ = result.Cook!.Diagnostics.Should().Contain(diagnostic =>
            diagnostic.Code == "material.texture_reference_invalid"
            && diagnostic.Message.Contains("/Content/Materials/Broken.omat", StringComparison.Ordinal)
            && diagnostic.Message.Contains("base_color", StringComparison.Ordinal)
            && diagnostic.Message.Contains("texture descriptor is missing", StringComparison.Ordinal));
    }

    /// <summary>A material its reader refuses reports the reader's problem against the material.</summary>
    /// <returns>The asynchronous test operation.</returns>
    [TestMethod]
    public async Task CookMaterialAsync_WhenTexturePathIsInvalid_ShouldReportTheMaterialProblem()
    {
        using var workspace = new MaterialWorkspace();
        var materialPath = Path.Combine(workspace.Root, "Content", "Materials", "Invalid.omat.json");
        Directory.CreateDirectory(Path.GetDirectoryName(materialPath)!);
        const string Contents = """
            { "name": "Invalid", "textures": { "base_color": { "virtual_path": 42 } } }
            """;
        await File.WriteAllTextAsync(materialPath, Contents, this.TestContext.CancellationToken).ConfigureAwait(false);
        var service = CreateService(workspace);

        var result = await service.CookMaterialAsync(
            new MaterialCookRequest(
                AssetPath.Parse("/Content/Materials/Invalid.omat"),
                FileSystemPath.From(workspace.Root),
                FileSystemPath.From(Path.Combine(workspace.Root, "Content", "Materials", "Invalid.omat.json"))),
            this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.State.Should().Be(MaterialCookState.Failed);
        _ = result.Cook!.Diagnostics.Should().Contain(diagnostic =>
            diagnostic.Code == MaterialSourceCodes.SchemaMismatch
            && diagnostic.AffectedVirtualPath == "/Content/Materials/Invalid.omat");
    }

    private static MaterialCookService CreateService(MaterialWorkspace workspace)
        => new(workspace.NativePipeline.Pipeline, workspace.Session, NullLogger<MaterialCookService>.Instance);

    private static AssetPath IdentityOf(string path)
    {
        var normalized = path.Replace('\\', '/');
        return AssetPath.Parse("/Content" + normalized[normalized.LastIndexOf("/Materials/", StringComparison.Ordinal)..^".json".Length]);
    }

    private static async Task WriteMaterialAsync(string path, MaterialSource material)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var stream = File.Create(path);
        await using (stream.ConfigureAwait(false))
        {
            MaterialSourceWriter.Write(stream, material, IdentityOf(path));
        }
    }

    // An sRGB albedo texture of the image Surface.tga beside it.
    private static TextureDocument SurfaceTexture()
        => AuthoredFiles.Texture("/Content/Textures/Surface.otex", "Surface.tga")
            .Set("/intent", "albedo")
            .Set("/decode", new System.Text.Json.Nodes.JsonObject { ["color_space"] = "srgb" })
            .Set("/output", new System.Text.Json.Nodes.JsonObject { ["format"] = "rgba8_srgb" });

    private static MaterialSource CreateMaterial(string name, float metallicFactor, float roughnessFactor)
        => new(
            name: name,
            pbrMetallicRoughness: new MaterialPbrMetallicRoughness(
                baseColorR: 0.4f,
                baseColorG: 0.25f,
                baseColorB: 0.1f,
                baseColorA: 1.0f,
                metallicFactor: metallicFactor,
                roughnessFactor: roughnessFactor),
            alphaMode: MaterialAlphaMode.Opaque,
            alphaCutoff: 0.5f,
            doubleSided: false);

    private sealed partial class MaterialWorkspace : IDisposable
    {
        private Oxygen.Editor.ContentPipeline.Testing.NativeContentPipelineFixture? nativePipeline;

        public MaterialWorkspace(string authoringFolder = "Content")
        {
            this.Root = Path.Combine(Path.GetTempPath(), "oxygen-content-pipeline-tests", Guid.NewGuid().ToString("N"));
            var project = TestProject.Create(new RealFileSystem(), this.Root, [new ProjectMount(TestProject.ContentMount, MountKind.Source, authoringFolder)]).Context;
            _ = TestProject.SaveProjectFile(project);
            this.Session = new TestSession(project);
            this.CookCoordinator = new ContentCookCoordinator(this.Session, NullLogger<ContentCookCoordinator>.Instance);
        }

        public string Root { get; }

        public string CookedRoot
        {
            get
            {
                var head = System.Text.Json.JsonSerializer.Deserialize<global::Oxygen.Managed.Assets.Persistence.Publication.CookPublicationHead>(File.ReadAllBytes(global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationPaths.Head(this.Root)), global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationDocument.JsonOptions)!;
                var document = System.Text.Json.JsonSerializer.Deserialize<global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationDocument>(File.ReadAllBytes(global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationPaths.Document(this.Root, head.PublicationId)), global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationDocument.JsonOptions)!;
                return document.Roots.Single(static root => root.Owner == global::Oxygen.Editor.ContentPipeline.Publication.CookPublicationRootOwner.Project && string.Equals(root.Name, "Content", StringComparison.Ordinal)).ResolvePath(this.Root);
            }
        }

        public TestSession Session { get; }

        public ContentCookCoordinator CookCoordinator { get; }

        public Oxygen.Editor.ContentPipeline.Testing.NativeContentPipelineFixture NativePipeline => this.nativePipeline ??= new(this.Session, this.CookCoordinator);

        // The cooked descriptor of an asset of the Content root, where the root's index places it.
        public string CookedDescriptor(string virtualPath)
        {
            var root = this.CookedRoot;
            using var index = File.OpenRead(Path.Combine(root, "container.index.bin"));
            return Path.Combine(root, LooseCookedIndex.Read(index).Assets.Single(asset => string.Equals(asset.VirtualPath, virtualPath, StringComparison.Ordinal)).DescriptorRelativePath);
        }

        public void Dispose()
        {
            this.Session.End();
            this.CookCoordinator.Dispose();
            this.Session.Dispose();
            if (Directory.Exists(this.Root))
            {
                Directory.Delete(this.Root, recursive: true);
            }
        }
    }
}
