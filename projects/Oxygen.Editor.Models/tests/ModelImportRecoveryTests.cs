// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.Models.Testing;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Models.Tests;

/// <summary>
/// A record that is not valid keeps every part the current schema accepts and loses the others alone, so that importing
/// the model again keeps the user's settings; without its source, settings or source identity nothing is kept.
/// </summary>
[TestClass]
public sealed class ModelImportRecoveryTests
{
    private const string Car = "/Content/Car.glb";

    private static readonly AssetPath Identity = AssetPath.Parse(Car);

    [TestMethod]
    public void From_SurfaceProvenanceInAnOlderFormat_KeepsEverythingElse()
    {
        var record = CreateRecord();
        var recovery = Recover(record, static root => root["surface_provenance"]!["schema_version"] = ModelImportSettings.SurfaceProvenanceVersion - 1);

        var kept = recovery.Settings!;
        _ = kept.ToBytes().Should().Equal(record.ToBytes(), "the record had no surfaces, and the rest of it is valid");
        _ = recovery.Reason.Should().Contain("surface IDs").And.Contain("older format");
        _ = recovery.KeepsUserChoices.Should().BeTrue("an import establishes the surface IDs");
    }

    [TestMethod]
    public void From_ASettingTheSchemaRefuses_LosesThatSettingAlone()
    {
        var recovery = Recover(CreateRecord(), static root => root["settings"]!["retired_policy"] = "always");

        _ = recovery.Settings!.Settings.TryGetProperty("retired_policy", out _).Should().BeFalse();
        _ = recovery.Settings.Settings.GetProperty("unit_policy").GetString().Should().Be("preserve");
        _ = recovery.Reason.Should().Contain("'retired_policy'");
        _ = recovery.KeepsUserChoices.Should().BeFalse();
    }

    [TestMethod]
    public void From_APartTheRecordCanDoWithout_LosesThatPartAlone()
    {
        var record = CreateRecord();

        var recovery = Recover(record, static root => root["node_continuity"] = "none");

        _ = recovery.Settings!.NodeContinuity.Should().BeEmpty();
        _ = recovery.Settings.SourceIdentity.Should().Be(record.SourceIdentity);
        _ = recovery.Reason.Should().Contain("node continuity");
        _ = recovery.KeepsUserChoices.Should().BeFalse("the user chose which nodes continue");
    }

    [TestMethod]
    [DataRow("source")]
    [DataRow("settings")]
    [DataRow("source_identity")]
    public void From_ARecordWithoutWhatNamesItsModel_KeepsNothing(string property)
        => _ = Recover(CreateRecord(), root => root.AsObject().Remove(property)).Settings.Should().BeNull();

    [TestMethod]
    [DataRow("{")]
    [DataRow("[]")]
    public void From_AFileThatIsNoRecord_KeepsNothing(string text)
        => _ = ModelImportRecovery.From(Encoding.UTF8.GetBytes(text), Identity).Settings.Should().BeNull();

    [TestMethod]
    public void From_ARecordOfANewerEditor_KeepsNothing()
    {
        _ = Recover(CreateRecord(), static root => root["schema_version"] = ModelImportSettings.CurrentSchemaVersion + 1).Settings.Should().BeNull("importing it would lose what the newer editor wrote");
        _ = Recover(CreateRecord(), static root => root["surface_provenance"]!["schema_version"] = ModelImportSettings.SurfaceProvenanceVersion + 1).Settings.Should().BeNull();
    }

    [TestMethod]
    public void RewriteSource_ChangesTheSourceAlone()
    {
        var root = JsonNode.Parse(CreateRecord().ToBytes())!;
        root["surface_provenance"]!["schema_version"] = ModelImportSettings.SurfaceProvenanceVersion - 1;

        var rewritten = JsonNode.Parse(ModelImportRecovery.RewriteSource(Encoding.UTF8.GetBytes(root.ToJsonString()), "Coupe.glb"))!;

        root["source"] = "Coupe.glb";
        _ = JsonNode.DeepEquals(rewritten, root).Should().BeTrue("what cannot be read stays as it is");
    }

    private static ModelImportSettings CreateRecord()
        => ModelRecords.Create(Car, Car, JsonSerializer.SerializeToElement(new Dictionary<string, string>(StringComparer.Ordinal) { ["name"] = "Car", ["unit_policy"] = "preserve" }))
            .WithContinuity("Body/Door_Front_L", "Body/Door_FL");

    private static ModelImportRecovery Recover(ModelImportSettings record, Action<JsonNode> change)
    {
        var root = JsonNode.Parse(record.ToBytes())!;
        change(root);
        return ModelImportRecovery.From(Encoding.UTF8.GetBytes(root.ToJsonString()), Identity);
    }
}
