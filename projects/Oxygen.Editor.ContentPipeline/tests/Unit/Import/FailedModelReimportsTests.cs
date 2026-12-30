// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Subjects;
using AwesomeAssertions;
using Moq;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Catalog;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentPipeline.Unit.Tests.Import;

/// <summary>A model whose reimport failed is a problem of the project until one succeeds or the model is gone.</summary>
[TestClass]
internal sealed class FailedModelReimportsTests : IDisposable
{
    private static readonly AssetPath Chair = AssetPath.Parse("/Content/Chair.fbx");

    private readonly TestProject project = TestProject.Create(new MockFileSystem());
    private readonly TestSession session;
    private readonly Mock<ICookRunService> runs = new();
    private readonly Subject<AssetChange> changes = new();
    private readonly FailedModelReimports failures;

    public FailedModelReimportsTests()
    {
        _ = this.project.WriteFile(Chair.VirtualPath, "fbx");
        this.session = new(this.project.Context);
        this.failures = new(this.session, this.runs.Object, Mock.Of<IAssetCatalog>(catalog => catalog.Changes == this.changes));
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.failures.Dispose();
        this.changes.Dispose();
        this.session.Dispose();
    }

    [TestMethod]
    public void AFailedReimport_IsAProblemWithItsReason_UntilOneSucceeds()
    {
        this.Complete(CookRunState.Failed, isReimport: true);

        var problem = this.failures.Problems.Should().ContainSingle().Which.Should().BeOfType<ModelReimportFailedProblem>().Subject;
        _ = (problem.Model, problem.Reason).Should().Be((Chair, "The file is damaged."));

        this.Complete(CookRunState.Cancelled, isReimport: true);
        _ = this.failures.Problems.Should().ContainSingle("a cancelled run says nothing about the model");

        this.Complete(CookRunState.SucceededWithWarnings, isReimport: true);
        _ = this.failures.Problems.Should().BeEmpty();
    }

    [TestMethod]
    public void AFailedCook_IsNotAFailedReimport()
    {
        this.Complete(CookRunState.Failed, isReimport: false);

        _ = this.failures.Problems.Should().BeEmpty();
    }

    [TestMethod]
    public void ADeletedModel_HasNoProblem()
    {
        this.Complete(CookRunState.Failed, isReimport: true);
        this.project.Context.FileSystem.File.Delete(this.project.Context.Find(Chair)!.File.FullPath);

        this.changes.OnNext(new(AssetChangeKind.Removed, Chair));

        _ = this.failures.Problems.Should().BeEmpty();
    }

    private void Complete(CookRunState state, bool isReimport)
    {
        var id = Guid.NewGuid();
        this.runs.Raise(static service => service.RunChanged += null, new CookRunChangedEventArgs(new CookRunSnapshot
        {
            OperationId = id,
            ProjectId = this.session.Context.ProjectId,
            ProjectRoot = this.session.Context.ProjectRoot,
            DisplayName = Chair.Name,
            Request = new(CookTargetKind.Asset, Chair) { IsReimport = isReimport },
            State = state,
            CompletedAt = DateTimeOffset.UnixEpoch,
            Diagnostics = state != CookRunState.Failed ? [] :
            [
                new DiagnosticRecord { OperationId = id, Domain = FailureDomain.AssetImport, Severity = DiagnosticSeverity.Error, Code = AssetImportDiagnosticCodes.ImportFailed, Message = "The file is damaged." },
            ],
        }));
    }
}
