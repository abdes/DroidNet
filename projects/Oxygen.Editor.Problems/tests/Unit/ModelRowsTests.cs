// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Controls.Feedback;
using Oxygen.Editor.Models;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Problems.Unit.Tests.TestSupport;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems.Unit.Tests;

/// <summary>
/// The models that importing again repairs are one row, which imports them all or one and stays until it is done; a model
/// whose settings are lost asks for them.
/// </summary>
[TestClass]
internal sealed class ModelRowsTests : IDisposable
{
    private static readonly AssetPath Chair = AssetPath.Parse("/Content/Chair.fbx");
    private static readonly AssetPath Lamp = AssetPath.Parse("/Content/Lamp.glb");
    private static readonly AssetPath Broken = AssetPath.Parse("/Content/Broken.glb");

    private readonly ProblemsPanel panel = new();

    /// <inheritdoc/>
    public void Dispose() => this.panel.Dispose();

    [TestMethod]
    public void Rows_ModelsToReimport_AreOneWarning_AndALostOneIsItsOwnError()
    {
        _ = this.panel.Report(Outdated(Chair), Outdated(Lamp), Lost(Broken));

        var row = this.panel.Row<ModelsToReimportRow>();

        _ = row.Severity.Should().Be(FindingSeverity.Warning);
        _ = row.Models.Select(static model => model.Model).Should().Equal(Chair, Lamp);
        _ = row.Message.Should().StartWith("2 models");
        _ = this.panel.Row<LostModelSettingsRow>().Severity.Should().Be(FindingSeverity.Error);
        _ = (this.panel.Model.ErrorCount, this.panel.Model.WarningCount).Should().Be((1, 1), "the counts are of causes");
    }

    [TestMethod]
    public async Task ReimportAll_ImportsEachModel_ShowsItsProgress_AndLeavesWhenDone()
    {
        var source = this.panel.Report(Outdated(Chair), Outdated(Lamp));
        var row = this.panel.Row<ModelsToReimportRow>();
        var steps = new List<double>();
        _ = this.panel.Pipeline.Setup(service => service.ReimportSourceAsync(It.IsAny<AssetPath>(), this.panel.Session.Context, It.IsAny<CancellationToken>()))
            .ReturnsAsync((AssetPath model, ProjectContext _, CancellationToken _) =>
            {
                steps.Add(row.Progress);
                source.Set(model == Chair ? [Outdated(Lamp)] : []);
                _ = this.panel.Model.Rows.Should().Contain(row, "the row stays while it repairs the last model");
                return Result(OperationStatus.Succeeded);
            });

        await row.ReimportAllCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        _ = steps.Should().HaveCount(2).And.BeInAscendingOrder();
        _ = this.panel.Model.IsEmpty.Should().BeTrue();
        _ = this.panel.Model.Outcome.Text.Should().Contain("2 of 2");
    }

    [TestMethod]
    public async Task ReimportAll_AFailure_DoesNotStopTheOthers()
    {
        this.Answer(Chair, OperationStatus.Failed);
        this.Answer(Lamp, OperationStatus.Succeeded);
        _ = this.panel.Report(Outdated(Chair), Outdated(Lamp));

        await this.panel.Row<ModelsToReimportRow>().ReimportAllCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        this.VerifyReimported(Chair, Times.Once());
        this.VerifyReimported(Lamp, Times.Once());
        _ = this.panel.Model.Outcome.Text.Should().Contain("1 of 2");
    }

    [TestMethod]
    public async Task Reimport_OfOneModel_ImportsItAlone()
    {
        this.Answer(Lamp, OperationStatus.Succeeded);
        _ = this.panel.Report(Outdated(Chair), Outdated(Lamp));
        var row = this.panel.Row<ModelsToReimportRow>();

        await row.Models.Single(static model => model.Model == Lamp).ReimportCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        this.VerifyReimported(Lamp, Times.Once());
        this.VerifyReimported(Chair, Times.Never());
    }

    [TestMethod]
    public void AFailedReimport_IsAnErrorWithItsReason_InTheSameRow()
    {
        _ = this.panel.Report(new ModelReimportFailedProblem(Chair, "The file is damaged."), new ModelReimportFailedProblem(Broken, "Its settings are lost."), Lost(Broken));

        var row = this.panel.Row<ModelsToReimportRow>();

        _ = row.Severity.Should().Be(FindingSeverity.Error);
        _ = row.Caption.Should().Be("The file is damaged.");
        _ = row.ReimportLabel.Should().Be("Try again");
        _ = row.Models.Should().ContainSingle("trying again does not help a model whose settings are lost");
    }

    [TestMethod]
    public void Caption_SaysWhetherTheUsersSettingsAreKept()
    {
        var source = this.panel.Report(Outdated(Chair, keepsChoices: true));
        var kept = this.panel.Row<ModelsToReimportRow>().Caption;

        source.Set(Outdated(Chair, keepsChoices: false));

        _ = this.panel.Row<ModelsToReimportRow>().Caption.Should().NotBe(kept);
    }

    [TestMethod]
    public async Task ChooseSettings_AsksForThem_AndCancellingImportsNothing()
    {
        _ = this.panel.Project.WriteFile(Broken.VirtualPath, "glTF");
        _ = this.panel.Report(Lost(Broken));
        _ = this.panel.Prompt.Setup(static prompt => prompt.ShowAsync(It.IsAny<ModelImportPromptRequest>(), It.IsAny<CancellationToken>())).ReturnsAsync((ModelImportPlan?)null);

        await this.panel.Row<LostModelSettingsRow>().ChooseSettingsCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        var source = this.panel.Session.Context.Find(Broken)!.File.FullPath;
        this.panel.Prompt.Verify(prompt => prompt.ShowAsync(It.Is<ModelImportPromptRequest>(request => request.Files.SequenceEqual(new[] { source })), It.IsAny<CancellationToken>()), Times.Once);
        this.panel.Pipeline.Verify(static service => service.ImportSourcesAsync(It.IsAny<IReadOnlyList<SceneImportRequest>>(), It.IsAny<ImportRunSettings>(), It.IsAny<CancellationToken>()), Times.Never);
    }

    [TestMethod]
    public void ARecordThatOnlyCouldNotBeOpened_IsNotReplaced()
    {
        _ = this.panel.Report(new UnreadableModelRecordProblem(Record(Broken) with { IsInaccessible = true }));

        _ = this.panel.Row<LostModelSettingsRow>().CanChooseSettings.Should().BeFalse("the file may still hold the settings");
    }

    private static UnreadableModelRecordProblem Outdated(AssetPath model, bool keepsChoices = true)
    {
        var record = Record(model);
        var settings = ModelImportSettings.Create(model, model.Name, ModelImportSettings.DefaultSettings(model.Name), new Guid("01890000-0000-7000-8000-000000000001"));
        return new(record with { Recovered = new(record.RecordPath, settings, record.RecordPath), KeepsUserChoices = keepsChoices });
    }

    private static UnreadableModelRecordProblem Lost(AssetPath model) => new(Record(model));

    private static ModelImportRecordProblem Record(AssetPath model)
        => new(@"C:\Project" + model.VirtualPath.Replace('/', '\\') + ModelImportSettings.RecordSuffix, "Its surface IDs are in an older format.") { Identity = model };

    private static ContentCookResult Result(OperationStatus status)
        => new(Guid.NewGuid(), CookTargetKind.Asset, status, [], [], Inspection: null, Validation: null);

    private void Answer(AssetPath model, OperationStatus status)
        => _ = this.panel.Pipeline.Setup(service => service.ReimportSourceAsync(model, this.panel.Session.Context, It.IsAny<CancellationToken>())).ReturnsAsync(Result(status));

    private void VerifyReimported(AssetPath model, Times times)
        => this.panel.Pipeline.Verify(service => service.ReimportSourceAsync(model, this.panel.Session.Context, It.IsAny<CancellationToken>()), times);
}
