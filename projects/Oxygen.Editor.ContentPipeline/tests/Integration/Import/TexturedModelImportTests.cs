// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Models;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;
using static Oxygen.Editor.ContentPipeline.TestSupport.CookScenario;
using static Oxygen.Editor.ContentPipeline.TestSupport.IncrementalCookScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Import;

[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class TexturedModelImportTests
{
    public TestContext TestContext { get; set; } = null!;

    /// <summary>The textures each imported material binds read back from the cooked materials, as the Model Editor's
    /// Selected texture group lists them.</summary>
    /// <returns>The import and read.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task AnImportedMaterialsTexturesAreReadFromItsCookedMaterial()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var original = Path.Combine(workspace.Root, "incoming");
        _ = Directory.CreateDirectory(original);
        var primary = Path.Combine(original, "model.gltf");
        File.Copy(Path.Combine(AppContext.BaseDirectory, "Fixtures", "static_textured_triangle.gltf"), primary);
        File.Copy(Path.Combine(AppContext.BaseDirectory, "Fixtures", "static_textured_checker.png"), Path.Combine(original, "static_textured_checker.png"));
        var cook = NativeCook.Create(workspace);
        var request = new SceneImportRequest(workspace.ProjectContext, primary, "Textured", AssetPath.Parse("/Content/Models"));
        var imported = await cook.Service.ImportSourceAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);
        AssertCookSucceeded(imported);

        var textures = await cook.Service.ReadTexturesAsync(workspace.ProjectContext, imported.RetainedSourceUri!, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = textures.Should().ContainSingle().Which.Value.Should().ContainSingle();
    }

    /// <summary>External images remain portable after the original files disappear and the retained model is edited.</summary>
    /// <param name="extension">The native model format.</param>
    /// <returns>The import/reimport verification.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    [DataRow("gltf")]
    [DataRow("fbx")]
    public async Task TexturedModelImportRetainsItsImageAndReimports(string extension)
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var original = Path.Combine(workspace.Root, "incoming");
        _ = Directory.CreateDirectory(original);
        var primary = Path.Combine(original, "model." + extension);
        File.Copy(Path.Combine(AppContext.BaseDirectory, "Fixtures", "static_textured_triangle." + extension), primary);
        const string imageName = "static_textured_checker.png";
        File.Copy(Path.Combine(AppContext.BaseDirectory, "Fixtures", imageName), Path.Combine(original, imageName));
        var cook = NativeCook.Create(workspace);
        var pipeline = cook.Service;
        var request = new SceneImportRequest(workspace.ProjectContext, primary, "Textured", AssetPath.Parse("/Content/Models"));

        var imported = await pipeline.ImportSourceAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        AssertCookSucceeded(imported);
        _ = imported.IsPublished.Should().BeTrue();
        _ = imported.Diagnostics.Should().NotContain(issue => issue.Code == "material.texture_missing");
        var retainedUri = imported.RetainedSourceUri!;
        var retained = CookInputResolver.Resolve(workspace.ProjectContext, retainedUri, ContentCookInputRole.Primary).SourceAbsolutePath.FullPath;
        var retainedImage = Path.Combine(Path.GetDirectoryName(retained)!, imageName);
        _ = File.Exists(retainedImage).Should().BeTrue();
        _ = (await File.ReadAllBytesAsync(retainedImage, this.TestContext.CancellationToken).ConfigureAwait(false))
            .Should().Equal(await File.ReadAllBytesAsync(Path.Combine(original, imageName), this.TestContext.CancellationToken).ConfigureAwait(false));
        var record = ModelRecordLookup.Find(workspace.ProjectContext, workspace.ProjectContext.FindByFilePath(FileSystemPath.From(retained))!.Identity);
        _ = record.Settings.Settings.GetProperty("tangents_policy").GetString().Should().Be("generate");
        _ = record.Settings.SourceIdentity.Should().Be(request.SourceIdentity);
        _ = record.RecordPath.Should().Be(retained + ModelImportSettings.RecordSuffix);
        _ = record.Settings.SurfaceProvenance.GetProperty("schema_version").GetInt32().Should().Be(EngineSchemaVersions.SurfaceProvenance);
        _ = record.Settings.SurfaceProvenance.TryGetProperty("source_identity", out _).Should().BeFalse("the record's identity is the provenance's");
        _ = record.Settings.SourceFingerprint.Should().NotBeNull("the import established what it read");

        File.Delete(primary);
        File.Delete(Path.Combine(original, imageName));
        var text = await File.ReadAllTextAsync(retained, this.TestContext.CancellationToken).ConfigureAwait(false);
        if (string.Equals(extension, "gltf", StringComparison.Ordinal))
        {
            var document = JsonNode.Parse(text)!;
            document["nodes"]![0]!["translation"]![0] = 9;
            text = document.ToJsonString();
        }
        else
        {
            text = text.Replace("\"A\",1,2,3", "\"A\",9,2,3", StringComparison.Ordinal);
        }

        await File.WriteAllTextAsync(retained, text, this.TestContext.CancellationToken).ConfigureAwait(false);
        var reimported = await pipeline.ReimportSourceAsync(retainedUri, workspace.ProjectContext, this.TestContext.CancellationToken).ConfigureAwait(false);
        AssertCookSucceeded(reimported);
        _ = reimported.IsPublished.Should().BeTrue();
        _ = reimported.Diagnostics.Should().NotContain(issue => issue.Code == "material.texture_missing");
        _ = (await pipeline.CookAssetAsync(retainedUri, this.TestContext.CancellationToken).ConfigureAwait(false)).IsUpToDate.Should().BeTrue();
    }
}
