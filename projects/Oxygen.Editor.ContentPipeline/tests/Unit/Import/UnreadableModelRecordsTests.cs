// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Subjects;
using AwesomeAssertions;
using Moq;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Models.Testing;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Catalog;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentPipeline.Unit.Tests.Import;

/// <summary>
/// The models whose import record cannot be read are problems of the project from the moment it opens, until the record
/// is repaired.
/// </summary>
[TestClass]
internal sealed class UnreadableModelRecordsTests
{
    private const string Old = "/Content/Old.glb";
    private const string Broken = "/Content/Broken.glb";

    private static readonly TimeSpan Timeout = TimeSpan.FromSeconds(5);

    private readonly TestProject project = TestProject.Create(new MockFileSystem());

    [TestMethod]
    public void Look_ListsEachModel_AsAWarningWhenReimportingRepairsIt()
    {
        _ = ModelRecords.WriteOutdated(this.project.Context, ModelRecords.Create(Old, Old));
        _ = ModelRecords.WriteDamaged(this.project.Context, Broken);
        _ = ModelRecords.Write(this.project.Context, "/Content/Car.glb", "/Content/Car.glb");
        using var session = new TestSession(this.project.Context);
        using var changes = new Subject<AssetChange>();
        using var records = new UnreadableModelRecords(session, Mock.Of<ICookRunService>(), CatalogOf(changes));

        records.Look();

        _ = records.Problems.Should().AllBeOfType<UnreadableModelRecordProblem>();
        _ = records.Problems.Cast<UnreadableModelRecordProblem>().Select(static problem => (problem.Model.VirtualPath, problem.Severity)).Should().BeEquivalentTo([(Old, DiagnosticSeverity.Warning), (Broken, DiagnosticSeverity.Error)]);
        _ = records.Problems.Should().OnlyContain(static problem => problem.Code == ModelRecordUnreadableException.Code);
    }

    [TestMethod]
    public void ARepairedRecordLeavesTheProblemsWhenItsFileChanges()
    {
        _ = ModelRecords.WriteDamaged(this.project.Context, Broken);
        using var session = new TestSession(this.project.Context);
        using var changes = new Subject<AssetChange>();
        using var records = new UnreadableModelRecords(session, Mock.Of<ICookRunService>(), CatalogOf(changes));
        records.Look();
        using var emptied = new ManualResetEventSlim();
        records.ProblemsChanged += (_, _) =>
        {
            if (records.Problems.Count == 0)
            {
                emptied.Set();
            }
        };

        _ = ModelRecords.Write(this.project.Context, Broken, Broken);
        changes.OnNext(new(AssetChangeKind.Updated, AssetPath.Parse(Broken + ".import.json")));

        _ = emptied.Wait(Timeout).Should().BeTrue();
    }

    private static IAssetCatalog CatalogOf(IObservable<AssetChange> changes)
        => Mock.Of<IAssetCatalog>(catalog => catalog.Changes == changes);
}
