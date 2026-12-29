// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using AwesomeAssertions;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Models;
using Oxygen.Editor.Models.Testing;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Compatibility;
using Oxygen.Managed.Core.Diagnostics;
using static Oxygen.Editor.ContentPipeline.TestSupport.RetainedModelScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Import;

/// <summary>
/// A model whose import record cannot be read is recovered from the editor: reimporting it keeps what can be read,
/// importing it again replaces a damaged record once the user agreed, and a cook of the project names the models it leaves
/// out.
/// </summary>
[TestClass]
internal sealed class UnreadableRecordTests
{
    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task ReimportSource_OutdatedSurfaceProvenance_KeepsTheSettingsAndCooksTheModel()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var source = await WriteRetainedModelAsync(workspace, "Model", "gltf", this.TestContext.CancellationToken).ConfigureAwait(false);
        var before = ModelRecords.Read(workspace.ProjectContext, source.VirtualPath);
        _ = ModelRecords.WriteOutdated(workspace.ProjectContext, before);

        var result = await NativeCook.Create(workspace).Service.ReimportSourceAsync(source, workspace.ProjectContext, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, result.Diagnostics.Select(static issue => issue.Message)));
        var after = ModelRecords.Read(workspace.ProjectContext, source.VirtualPath);
        _ = JsonElement.DeepEquals(after.Settings, before.Settings).Should().BeTrue("the settings could be read");
        _ = after.SourceIdentity.Should().Be(before.SourceIdentity);
        _ = after.SurfaceProvenance.GetProperty("geometries").GetArrayLength().Should().BePositive("the import establishes the surfaces again");
    }

    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task CookProject_AModelWhoseRecordCannotBeRead_CooksTheRestAndNamesTheModel()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        workspace.WriteMaterial("Content/Materials/Red.omat.json", "Red");
        var source = await WriteRetainedModelAsync(workspace, "Model", "gltf", this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = ModelRecords.WriteDamaged(workspace.ProjectContext, source.VirtualPath);

        var result = await NativeCook.Create(workspace).Service.CookProjectAsync(this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.SucceededWithWarnings, string.Join(Environment.NewLine, result.Diagnostics.Select(static issue => issue.Message)));
        var leftOut = result.Diagnostics.Should().ContainSingle(static issue => issue.Code == AssetImportDiagnosticCodes.RecordUnreadable).Subject;
        _ = (leftOut.Severity, leftOut.AffectedVirtualPath).Should().Be((DiagnosticSeverity.Warning, source.VirtualPath));
    }

    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task ImportSources_DamagedRecord_ReplacesItOnlyWhenAgreed()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var source = await WriteRetainedModelAsync(workspace, "Model", "gltf", this.TestContext.CancellationToken).ConfigureAwait(false);
        var recordPath = ModelRecords.WriteDamaged(workspace.ProjectContext, source.VirtualPath);
        var damaged = await File.ReadAllBytesAsync(recordPath, this.TestContext.CancellationToken).ConfigureAwait(false);
        var service = NativeCook.Create(workspace).Service;
        var request = new SceneImportRequest(workspace.ProjectContext, workspace.ProjectContext.Find(source)!.File.FullPath, "model", source.Parent!);

        var refused = await service.ImportSourcesAsync([request], ImportRunSettings.None, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = refused.Should().ContainSingle().Which.Diagnostics.Should().ContainSingle(static issue => issue.Code == AssetImportDiagnosticCodes.RecordUnreadable);
        _ = (await File.ReadAllBytesAsync(recordPath, this.TestContext.CancellationToken).ConfigureAwait(false)).Should().Equal(damaged);

        var replaced = await service.ImportSourcesAsync([request with { ReplacesUnreadableRecord = true }], ImportRunSettings.None, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = replaced.Should().ContainSingle().Which.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, replaced[0].Diagnostics.Select(static issue => issue.Message)));
        _ = ModelImportRecords.TryRead(workspace.ProjectContext, source).Should().NotBeNull();
    }
}
