// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using AwesomeAssertions;
using DroidNet.TimeMachine;
using Moq;
using Oxygen.Editor.Assets;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.Documents;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Problems.Unit.Tests.TestSupport;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Problems.Unit.Tests;

/// <summary>A missing asset is one row with every place that uses it; picking another repairs them all, or one, as one Undo
/// step.</summary>
[TestClass]
internal sealed class ReferenceProblemRowTests : IDisposable
{
    private const string Written = "/Props/Furniture/Chair.fbx/Chair.ogeo";
    private static readonly AssetPath Picked = AssetPath.Parse("/Props/Seats/Chair.fbx/Chair.ogeo");

    private readonly ProblemsPanel panel = new();
    private readonly HistoryKeeper history;

    public ReferenceProblemRowTests()
    {
        this.history = new HistoryKeeper(this);
        _ = this.panel.Histories.SetupGet(static service => service.GlobalHistory).Returns(this.history);
        _ = this.panel.Relocation.Setup(static service => service.CanRetarget(It.IsAny<UnresolvedReference>())).Returns(value: true);
        _ = this.panel.Relocation.Setup(static service => service.FindUnsavedDocuments()).Returns([]);
        _ = this.panel.Assets.SetupGet(static feed => feed.Items).Returns(Observable.Return<IReadOnlyList<AssetEntry>>([Entry(Picked.VirtualPath, AssetKind.Geometry), Entry("/Props/Seats/Chair.omat", AssetKind.Material)]));
        this.SavesDocuments(saved: true);
    }

    /// <inheritdoc/>
    public void Dispose() => this.panel.Dispose();

    [TestMethod]
    public void Rows_ReferencesToOneMissingAsset_AreOneRow()
    {
        this.Report(Reference("Garage", "$.nodes[0]"), Reference("Garage", "$.nodes[1]"), Reference("Dock", "$.nodes[0]"), Reference("Dock", "$.nodes[1]") with { Written = "/Props/Oak.omat", Resolved = "/Props/Oak.omat" });

        var rows = this.panel.Model.Rows.OfType<ReferenceProblemRow>().ToList();

        _ = rows.Select(static row => row.Places.Count).Should().BeEquivalentTo([3, 1]);
        var chair = rows.Single(static row => row.Places.Count == 3);
        _ = chair.Message.Should().Contain("3 places").And.Contain("Chair.ogeo");
        _ = chair.Caption.Should().Be("Garage and Dock");
    }

    [TestMethod]
    public void Places_AreNamedByTheNodeThatUsesTheAsset_ElseByTheAssetItself()
    {
        this.Report(Reference("Garage", "$.a") with { Owner = "Dock/Seat" }, Reference("Garage", "$.b"));

        _ = this.panel.Row<ReferenceProblemRow>().Places.Select(static place => (place.Name, place.Location)).Should().Equal(("Dock/Seat", "Garage"), ("Garage", string.Empty));
    }

    [TestMethod]
    public async Task Retarget_OfTheRow_RewritesEveryPlaceInOneStep()
    {
        UnresolvedReference[] references = [Reference("Garage", "$.nodes[0]"), Reference("Garage", "$.nodes[1]"), Reference("Dock", "$.nodes[0]")];
        this.Report(references);

        await this.panel.Row<ReferenceProblemRow>().Retarget.ApplyAsync(Picked).ConfigureAwait(false);

        this.VerifyRewritten(references);
    }

    [TestMethod]
    public async Task Retarget_OfAPlace_RewritesItAlone()
    {
        var first = Reference("Garage", "$.nodes[0]");
        this.Report(first, Reference("Dock", "$.nodes[0]"));

        await this.panel.Row<ReferenceProblemRow>().Places.Single(place => place.Reference == first).Retarget.ApplyAsync(Picked).ConfigureAwait(false);

        this.VerifyRewritten(first);
    }

    [TestMethod]
    public void Retarget_OffersTheFieldsTypeAndSearchesTheMissingName()
    {
        this.Report(Reference("Garage", "$.nodes[0]"));
        var retarget = this.panel.Row<ReferenceProblemRow>().Retarget;

        retarget.Begin();

        _ = retarget.Choices.SearchText.Should().Be("Chair");
        _ = retarget.Choices.Groups.SelectMany(static group => group.Rows).Select(static row => row.Choice.Asset).Should().Equal(Picked);
    }

    [TestMethod]
    public void Retarget_IsOfferedOnlyForWhatTheProjectCanRewrite()
    {
        var foreign = Reference("Garage", "$.nodes[0]");
        _ = this.panel.Relocation.Setup(service => service.CanRetarget(foreign)).Returns(value: false);
        this.Report(foreign, Reference("Dock", "$.nodes[0]") with { Written = "not an asset", Resolved = null });

        _ = this.panel.Model.Rows.OfType<ReferenceProblemRow>().Should().HaveCount(2).And.OnlyContain(static row => !row.Retarget.IsAvailable);
    }

    [TestMethod]
    public async Task Retarget_DocumentsNotSaved_ChangesNothingAndSaysSo()
    {
        this.SavesDocuments(saved: false);
        this.Report(Reference("Garage", "$.nodes[0]"));

        await this.panel.Row<ReferenceProblemRow>().Retarget.ApplyAsync(Picked).ConfigureAwait(false);

        _ = this.panel.Model.Outcome.HasText.Should().BeTrue();
        this.panel.Relocation.Verify(
            static service => service.RetargetAsync(It.IsAny<IReadOnlyList<UnresolvedReference>>(), It.IsAny<AssetPath>(), It.IsAny<string>(), It.IsAny<HistoryKeeper>(), It.IsAny<CancellationToken>()),
            Times.Never);
    }

    [TestMethod]
    public async Task Retarget_Refused_SaysWhy()
    {
        _ = this.panel.Relocation
            .Setup(static service => service.RetargetAsync(It.IsAny<IReadOnlyList<UnresolvedReference>>(), It.IsAny<AssetPath>(), It.IsAny<string>(), It.IsAny<HistoryKeeper>(), It.IsAny<CancellationToken>()))
            .ThrowsAsync(new AssetRelocationException("Garage.oscene.json changed."));
        this.Report(Reference("Garage", "$.nodes[0]"));

        await this.panel.Row<ReferenceProblemRow>().Retarget.ApplyAsync(Picked).ConfigureAwait(false);

        _ = this.panel.Model.Outcome.Text.Should().Be("Garage.oscene.json changed.");
    }

    private static UnresolvedReference Reference(string scene, string property)
        => new(FileSystemPath.From($@"C:\Project\Content\Levels\{scene}.oscene.json"), property, Written, Written, "reference.unresolved");

    private static AssetEntry Entry(string identity, AssetKind kind)
    {
        var path = AssetPath.Parse(identity);
        return new(path, path.Name, kind, AssetState.Source, DerivedState: null, AssetRuntimeAvailability.NotApplicable, identity, SourcePath: FileSystemPath.From(@"C:\Project" + identity.Replace('/', '\\')), DescriptorPath: null, CookedPath: null, AssetGuid: null, DiagnosticCodes: [], IsSelectable: true);
    }

    private void Report(params UnresolvedReference[] references)
        => _ = this.panel.Report([.. references.Select(static reference => new UnresolvedReferenceProblem(reference))]);

    private void SavesDocuments(bool saved)
        => _ = this.panel.Documents
            .Setup(static area => area.SaveBeforeAsync(SaveBeforeOperation.Retarget, It.IsAny<Func<CancellationToken, Task<IReadOnlyList<UnsavedDocument>>>>(), It.IsAny<CancellationToken>()))
            .ReturnsAsync(saved);

    private void VerifyRewritten(params UnresolvedReference[] references)
        => this.panel.Relocation.Verify(
            service => service.RetargetAsync(
                It.Is<IReadOnlyList<UnresolvedReference>>(rewritten => rewritten.SequenceEqual(references)),
                Picked,
                It.IsAny<string>(),
                this.history,
                It.IsAny<CancellationToken>()),
            Times.Once);
}
