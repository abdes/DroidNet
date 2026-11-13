// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.ContentPipeline.Testing;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentPipeline.Unit.Tests.Packing;

/// <summary>
/// The pak build over its ports: the mount check, the cook before packing, the PakTool command line built from the
/// project, and PakTool's report, with a fake PakTool that writes the report a real one would.
/// </summary>
[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class PakBuildServiceTests
{
    private const string Root = @"C:\Racer";
    private const string PakTool = @"C:\Oxygen\bin\Oxygen.Cooker.PakTool.exe";
    private static readonly FileSystemPath ContentRoot = FileSystemPath.From(@"C:\Racer\.cooked\generations\0001");
    private static readonly string Output = Path.Combine(Root, ".build", "paks", "Racer.pak");

    public TestContext TestContext { get; set; } = null!;

    /// <summary>PakTool packs the published cooked root, with the engine pak then each library pak, lowest first.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task PakToolPacksThePublishedRootAboveTheDependencyPaks()
    {
        using var fixture = new Fixture(("Vehicles", CookedLibraryFixture.Pak("Vehicles", "/Vehicles/Paint.omat")), ("Props", CookedLibraryFixture.Pak("Props", "/Props/Crate.omat")));
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 0) { Assets = 3, SizeBytes = 4096 };

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 7), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Succeeded);
        _ = result.Pak.Should().Be(FileSystemPath.From(Output));
        var request = fixture.Tool.Requests.Should().ContainSingle().Subject;
        _ = request.ExecutablePath.Should().Be(PakTool);
        var key = fixture.Session.Settings.Pak!.SourceKey.ToString("D");
        string[] expected =
        [
            "build",
            "--loose-source", ContentRoot.FullPath,
            "--dependency-pak", fixture.EnginePak.FullPath,
            "--dependency-pak", @"C:\Share\Vehicles.pak",
            "--dependency-pak", @"C:\Share\Props.pak",
            "--mounts", fixture.Tool.MountsPath!,
            "--out", Output,
            "--catalog-out", Path.Combine(Root, ".build", "paks", "Racer.catalog.json"),
            "--content-version", "7",
            "--source-key", key,
            "--diagnostics-file", fixture.Tool.ReportPath!,
            "--quiet",
            "--no-color",
        ];
        _ = request.Arguments.Should().Equal(expected);
        _ = fixture.Tool.Mounts.Should().Equal(
            new Dictionary<string, string>(StringComparer.Ordinal) { [TestProject.ContentMount] = "C:/Racer/Content" },
            "PakTool seals scripts from source mounts; the library paks are dependencies, never source mounts");
        _ = fixture.Tool.MountsRoot.Should().BeTrue("PakTool then reads no .mounts.json of the project");
        _ = fixture.Files.Directory.Exists(Path.GetDirectoryName(fixture.Tool.ReportPath)!).Should().BeFalse("the run's folder is removed once its report is read");
    }

    /// <summary>A shared source mount is another library's content: its sources seal scripts, but its cooked root is not packed.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task ASharedSourceMountIsNotPacked()
    {
        using var fixture = new Fixture(shared: @"D:\Studio\Examples");
        fixture.Publication.Publish([], new Dictionary<string, FileSystemPath>(StringComparer.Ordinal)
        {
            [TestProject.ContentMount] = ContentRoot,
            ["Examples"] = FileSystemPath.From(@"C:\Racer\.cooked\generations\0002"),
        });
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 0);

        _ = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        var arguments = fixture.Tool.Requests.Single().Arguments;
        _ = Sources(arguments).Should().Equal(ContentRoot.FullPath);
        _ = fixture.Tool.Mounts.Should().Equal(new Dictionary<string, string>(StringComparer.Ordinal)
        {
            [TestProject.ContentMount] = "C:/Racer/Content",
            ["Examples"] = "D:/Studio/Examples",
        });
    }

    /// <summary>The first build creates the pak's source key; the project keeps it with the version it built.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task TheFirstBuildCreatesTheSourceKeyTheProjectKeeps()
    {
        using var fixture = new Fixture();
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 0);

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Identity.Should().NotBeNull();
        var identity = result.Identity!;
        _ = identity.SourceKey.Version.Should().Be(7, "a pak's source key is a UUIDv7");
        _ = identity.ContentVersion.Should().Be(1);
        _ = fixture.Session.Settings.Pak.Should().Be(identity);
        fixture.Projects.Verify(projects => projects.SaveProjectSettingsAsync(Root, It.Is<ProjectSettings>(settings => settings.Pak == identity), It.IsAny<CancellationToken>()), Times.Once);
    }

    /// <summary>A later build packs with the source key the project keeps, and starts from the next content version.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task ALaterBuildKeepsTheProjectsSourceKey()
    {
        var kept = new PakIdentity(Guid.CreateVersion7(), 7);
        using var fixture = new Fixture(kept);
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 0);
        var request = fixture.Service.GetDefaultRequest(fixture.Session.Context, fixture.Session.Settings);

        _ = await fixture.Service.BuildAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = request.ContentVersion.Should().Be(8);
        _ = fixture.Tool.Requests.Single().Arguments.Should().ContainInOrder("--source-key", kept.SourceKey.ToString("D"));
        _ = fixture.Session.Settings.Pak.Should().Be(kept with { ContentVersion = 8 });
    }

    /// <summary>The default output is the project's pak below its build folder; a first build is version 1.</summary>
    [TestMethod]
    public void TheDefaultRequestIsTheProjectsPakBelowItsBuildFolder()
    {
        using var fixture = new Fixture();

        var request = fixture.Service.GetDefaultRequest(fixture.Session.Context, fixture.Session.Settings);

        _ = request.Should().Be(new PakBuildRequest(Output, 1));
        _ = request.CatalogPath.Should().Be(Path.Combine(Root, ".build", "paks", "Racer.catalog.json"));
    }

    /// <summary>A loose library refuses the build before the cook, and nothing runs.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task ALooseLibraryRefusesBeforeAnythingRuns()
    {
        using var fixture = new Fixture(("Interiors", null));

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        var refusal = result.Diagnostics.Should().ContainSingle().Subject;
        _ = refusal.Code.Should().Be(PakBuildDiagnosticCodes.DependencyNotPak);
        _ = refusal.AffectedPath.Should().Be(@"C:\Share\Interiors");
        fixture.Pipeline.Verify(pipeline => pipeline.CookProjectAsync(It.IsAny<CancellationToken>()), Times.Never);
        _ = fixture.Tool.Requests.Should().BeEmpty();
    }

    /// <summary>A cook that fails stops the build: a pak of a stale cook would ship old content.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task AFailedCookPacksNothing()
    {
        using var fixture = new Fixture();
        fixture.CookStatus = OperationStatus.Failed;

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        _ = result.Diagnostics.Should().ContainSingle().Which.Code.Should().Be(PakBuildDiagnosticCodes.CookFailed);
        _ = result.Cook.Should().NotBeNull();
        _ = fixture.Tool.Requests.Should().BeEmpty();
    }

    /// <summary>A project with no published cooked content has nothing to pack.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task NothingCookedIsNothingToPack()
    {
        using var fixture = new Fixture();
        fixture.Publication.Publish([]);

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Diagnostics.Should().ContainSingle().Which.Code.Should().Be(PakBuildDiagnosticCodes.NothingCooked);
        _ = fixture.Tool.Requests.Should().BeEmpty();
    }

    /// <summary>PakTool's findings keep its codes, and a failed build publishes nothing the project keeps.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task PakToolFindingsKeepTheirCodes()
    {
        using var fixture = new Fixture();
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 3)
        {
            Diagnostics = [new PakToolDiagnostic("error", "pak.plan.asset_reference_missing", "Reference to '/Vehicles/Paint.omat' resolves into no dependency pak of mount 'Vehicles'.")],
        };

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        _ = result.IsPublished.Should().BeFalse();
        var finding = result.Diagnostics.Should().ContainSingle().Subject;
        _ = finding.Code.Should().Be("pak.plan.asset_reference_missing");
        _ = finding.Severity.Should().Be(DiagnosticSeverity.Error);
        _ = finding.TechnicalMessage.Should().Contain("planning");
        _ = fixture.Session.Settings.Pak.Should().BeNull();
        fixture.Projects.Verify(projects => projects.SaveProjectSettingsAsync(It.IsAny<string>(), It.IsAny<ProjectSettings>(), It.IsAny<CancellationToken>()), Times.Never);
    }

    /// <summary>A build that publishes with warnings succeeds with them.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task WarningsArePublishedWithThePak()
    {
        using var fixture = new Fixture();
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 0)
        {
            Diagnostics = [new PakToolDiagnostic("warning", "pak.plan.texture_unused", "Texture 4 is held by no asset.")],
        };

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.SucceededWithWarnings);
        _ = result.IsPublished.Should().BeTrue();
        _ = result.Diagnostics.Should().ContainSingle().Which.Code.Should().Be("pak.plan.texture_unused");
    }

    /// <summary>The command's own error and the failed rollback steps of its publication are reported with their codes.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task ThePublicationsErrorAndIssuesAreReported()
    {
        using var fixture = new Fixture();
        fixture.Tool.Report = request => new PakToolReport(request.OutputPath, ExitCode: 4)
        {
            Error = ("paktool.publish.replace_failed", "Could not replace the pak.", request.OutputPath),
            PublicationIssues = [("paktool.publish.restore_failed", "The earlier catalog stays at its .previous backup.")],
        };

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        _ = result.Diagnostics.Select(static issue => issue.Code).Should().Equal("paktool.publish.replace_failed", "paktool.publish.restore_failed");
        _ = result.Diagnostics[0].AffectedPath.Should().Be(Output);
    }

    /// <summary>A preparation failure writes no report: the exit code and standard error say why.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task APreparationFailureReportsStandardError()
    {
        using var fixture = new Fixture();
        fixture.Tool.Exit = new ContentPipelineProcessResult(2, string.Empty, "error: paktool.prepare.path_conflict: --out and --catalog-out name one file\n");

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        var failure = result.Diagnostics.Should().ContainSingle().Subject;
        _ = failure.Code.Should().Be(PakBuildDiagnosticCodes.ToolFailed);
        _ = failure.Message.Should().Contain("exit code 2").And.Contain("paktool.prepare.path_conflict");
    }

    /// <summary>A report that describes another build is not read as this build's outcome.</summary>
    /// <returns>The asynchronous build.</returns>
    [TestMethod]
    public async Task AReportOfAnotherBuildIsRefused()
    {
        using var fixture = new Fixture();
        fixture.Tool.Report = _ => new PakToolReport(Path.Combine(Root, "Other.pak"), ExitCode: 0);

        var result = await fixture.Service.BuildAsync(new PakBuildRequest(Output, 1), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.Status.Should().Be(OperationStatus.Failed);
        _ = result.Diagnostics.Should().ContainSingle().Which.Code.Should().Be(PakBuildDiagnosticCodes.ReportInvalid);
        _ = fixture.Session.Settings.Pak.Should().BeNull();
    }

    // The values of every --loose-source option, in order.
    private static IEnumerable<string> Sources(IReadOnlyList<string> arguments)
        => arguments.Select(static (argument, index) => (argument, index)).Where(static pair => string.Equals(pair.argument, "--loose-source", StringComparison.Ordinal)).Select(pair => arguments[pair.index + 1]);

    private sealed class Fixture : IDisposable
    {
        private readonly FakeContentCookCoordinator coordinator;

        public Fixture(params (string Name, byte[]? Pak)[] libraries)
            : this(identity: null, shared: null, libraries)
        {
        }

        public Fixture(PakIdentity identity)
            : this(identity, shared: null)
        {
        }

        public Fixture(string shared)
            : this(identity: null, shared)
        {
        }

        // A shared source mount named Examples is bound to a folder outside the project when one is given.
        private Fixture(PakIdentity? identity, string? shared, params (string Name, byte[]? Pak)[] libraries)
        {
            _ = this.Files.Directory.CreateDirectory(Root);
            var bindings = new List<(string Name, string Location)>();
            foreach (var (name, pak) in libraries)
            {
                // A library without pak bytes is a loose cooked root.
                var location = pak is null ? $@"C:\Share\{name}" : $@"C:\Share\{name}.pak";
                if (pak is null)
                {
                    _ = this.Files.Directory.CreateDirectory(location);
                    this.Files.File.WriteAllBytes(Path.Combine(location, "container.index.bin"), CookedLibraryFixture.LooseIndex($"/{name}/Asset.omat"));
                }
                else
                {
                    _ = this.Files.Directory.CreateDirectory(@"C:\Share");
                    this.Files.File.WriteAllBytes(location, pak);
                }

                bindings.Add((name, location));
            }

            if (shared is not null)
            {
                _ = this.Files.Directory.CreateDirectory(shared);
                bindings.Add(("Examples", shared));
            }

            if (bindings.Count > 0)
            {
                _ = TestProject.BindMounts(this.Files, FileSystemPath.From(Root), [.. bindings]);
            }

            var info = new ProjectInfo(Guid.NewGuid(), "Racer", Category.Games, Root)
            {
                Mounts =
                [
                    new ProjectMount(TestProject.ContentMount, MountKind.Source, TestProject.ContentMount),
                    .. shared is null ? [] : new[] { new ProjectMount("Examples", MountKind.Source) },
                    .. libraries.Select(static library => new ProjectMount(library.Name, MountKind.Cooked)),
                ],
                Settings = new ProjectSettings { Pak = identity },
            };
            _ = this.Files.Directory.CreateDirectory(Path.Combine(Root, TestProject.ContentMount));
            this.Session = new TestSession(TestProject.Open(info, this.Files).Context);
            this.coordinator = new FakeContentCookCoordinator(this.Session);
            this.Publication = new FakeCookPublicationReader(this.Session.Context.ProjectId, this.Session.Context.ProjectRoot);
            this.Publication.Publish([], new Dictionary<string, FileSystemPath>(StringComparer.Ordinal) { [TestProject.ContentMount] = ContentRoot });
            this.Tool = new FakePakTool(this.Files);
            _ = this.Pipeline.Setup(pipeline => pipeline.CookProjectAsync(It.IsAny<CancellationToken>()))
                .ReturnsAsync(() => new ContentCookResult(Guid.NewGuid(), CookTargetKind.Project, this.CookStatus, [], [], Inspection: null, Validation: null));
            var tools = new Mock<IEngineContentPipelineToolLocator>();
            _ = tools.Setup(locator => locator.GetPakToolPath()).Returns(PakTool);
            this.Service = new PakBuildService(this.Session, this.coordinator, this.Pipeline.Object, this.Publication, new EngineContentPakFixture(), tools.Object, this.Tool, this.Projects.Object, NullLogger<PakBuildService>.Instance);
        }

        public MockFileSystem Files { get; } = new();

        public TestSession Session { get; }

        public FakeCookPublicationReader Publication { get; }

        public FakePakTool Tool { get; }

        public Mock<IContentPipelineService> Pipeline { get; } = new();

        public Mock<IProjectManagerService> Projects { get; } = new();

        public OperationStatus CookStatus { get; set; } = OperationStatus.Succeeded;

        public PakBuildService Service { get; }

        public FileSystemPath EnginePak { get; } = new EngineContentPakFixture().Path;

        public void Dispose()
        {
            this.coordinator.Dispose();
            this.Session.Dispose();
        }
    }

    // Writes the report a real PakTool writes at --diagnostics-file, or none, and ends with the exit code it states.
    private sealed class FakePakTool(MockFileSystem files) : IContentPipelineProcessRunner
    {
        public List<ContentPipelineProcessRequest> Requests { get; } = [];

        public Func<PakBuildRequest, PakToolReport>? Report { get; set; }

        public ContentPipelineProcessResult? Exit { get; set; }

        public string? ReportPath { get; private set; }

        public string? MountsPath { get; private set; }

        // The mounts the --mounts file binds, read while the run's folder exists.
        public IReadOnlyDictionary<string, string> Mounts { get; private set; } = new Dictionary<string, string>(StringComparer.Ordinal);

        public bool MountsRoot { get; private set; }

        public async Task<ContentPipelineProcessResult> RunAsync(ContentPipelineProcessRequest request, CancellationToken cancellationToken)
        {
            this.Requests.Add(request);
            var arguments = request.Arguments.ToList();
            this.ReportPath = arguments[arguments.IndexOf("--diagnostics-file") + 1];
            this.MountsPath = arguments[arguments.IndexOf("--mounts") + 1];
            using (var mounts = System.Text.Json.JsonDocument.Parse(await files.File.ReadAllTextAsync(this.MountsPath, cancellationToken).ConfigureAwait(false)))
            {
                this.Mounts = mounts.RootElement.GetProperty("mounts").EnumerateObject().ToDictionary(static mount => mount.Name, static mount => mount.Value.GetString()!, StringComparer.Ordinal);
                this.MountsRoot = mounts.RootElement.GetProperty("root").GetBoolean();
            }

            if (this.Report is not { } report)
            {
                return this.Exit ?? new ContentPipelineProcessResult(1, string.Empty, string.Empty);
            }

            var output = arguments[arguments.IndexOf("--out") + 1];
            var written = report(new PakBuildRequest(output, ushort.Parse(arguments[arguments.IndexOf("--content-version") + 1], System.Globalization.CultureInfo.InvariantCulture)));
            await files.File.WriteAllTextAsync(this.ReportPath, PakToolReports.Write(written), cancellationToken).ConfigureAwait(false);
            return new ContentPipelineProcessResult(written.ExitCode, string.Empty, string.Empty);
        }
    }
}
