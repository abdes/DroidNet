// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using AwesomeAssertions;
using DroidNet.Aura.Dialogs;
using Moq;
using Oxygen.Editor.ContentExplorer.Packing;
using Oxygen.Editor.ContentExplorer.Panes.ContentFolders;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentExplorer.UI.Tests.Packing;

/// <summary>
/// Build pak from the Cook button: a refusal lists the libraries that are not paks and opens the mounts dialog on
/// request; otherwise the dialog's choices build the pak, and the output is remembered on this machine.
/// </summary>
[TestClass]
public sealed class BuildPakWorkflowTests : DroidNet.Tests.VisualUserInterfaceTests
{
    private const string DefaultOutput = @"C:\Project\.build\paks\Test project.pak";
    private static readonly FileSystemPath EnginePak = FileSystemPath.From(@"C:\SDK\share\oxygen\engine.pak");

    [TestMethod]
    public Task ALooseLibraryShowsTheRefusalAndOpensTheMounts() => EnqueueAsync(async () =>
    {
        using var fixture = new Fixture();
        var refusal = new PakLibraryRefusal("Interiors", PakLibraryRefusalReason.LooseRoot, FileSystemPath.From(@"D:\Share\Interiors"), PakBuildDiagnosticCodes.DependencyNotPak, "loose");
        _ = fixture.Paks.Setup(value => value.Check(It.IsAny<ProjectContext>())).Returns(new PakDependencies([new(PakDependencyCheck.EngineLibrary, EnginePak)], [refusal]));
        fixture.Button = DialogButton.Primary;

        var result = await fixture.Workflow.BuildAsync().ConfigureAwait(true);

        _ = result.Should().BeNull();
        var shown = fixture.Shown.Should().ContainSingle().Subject;
        _ = shown.PrimaryButtonText.Should().Be("Open mounts…");
        var listed = shown.Content.Should().BeOfType<BuildPakRefusalView>().Subject.ViewModel!.Libraries.Should().ContainSingle().Subject;
        _ = (listed.Library, listed.Location, listed.Code).Should().Be(("Interiors", @"D:\Share\Interiors", PakBuildDiagnosticCodes.DependencyNotPak));
        fixture.Folders.Verify(value => value.ManageMountsAsync(), Times.Once());
        fixture.Paks.Verify(value => value.BuildAsync(It.IsAny<PakBuildRequest>(), It.IsAny<CancellationToken>()), Times.Never());
    });

    [TestMethod]
    public Task TheDialogsChoicesBuildThePakAndTheOutputIsRemembered() => EnqueueAsync(async () =>
    {
        using var fixture = new Fixture();
        fixture.Stored = new PakOutputSetting { ProjectId = fixture.Session.Context.ProjectId, Path = @"E:\Ship\Racer.pak" };
        fixture.Button = DialogButton.Primary;

        var result = await fixture.Workflow.BuildAsync().ConfigureAwait(true);

        _ = result.Should().NotBeNull();
        var model = fixture.Shown.Should().ContainSingle().Subject.Content.Should().BeOfType<BuildPakView>().Subject.ViewModel!;
        _ = model.OutputPath.Should().Be(@"E:\Ship\Racer.pak", "the output is remembered on this machine");
        _ = model.Dependencies.Should().ContainSingle().Which.Library.Should().Be(PakDependencyCheck.EngineLibrary);
        fixture.Paks.Verify(value => value.BuildAsync(new PakBuildRequest(@"E:\Ship\Racer.pak", 3), It.IsAny<CancellationToken>()), Times.Once());
        fixture.Settings.Verify(value => value.SaveSettingAsync(BuildPakWorkflow.OutputKey, It.Is<PakOutputSetting>(saved => saved.Path == @"E:\Ship\Racer.pak" && saved.ProjectId == fixture.Session.Context.ProjectId), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()), Times.Once());
    });

    [TestMethod]
    public Task AnOutputRememberedForAnotherProjectIsNotUsed() => EnqueueAsync(async () =>
    {
        using var fixture = new Fixture();
        fixture.Stored = new PakOutputSetting { ProjectId = Guid.NewGuid(), Path = @"E:\Other\Other.pak" };
        fixture.Button = DialogButton.Primary;

        _ = await fixture.Workflow.BuildAsync().ConfigureAwait(true);

        fixture.Paks.Verify(value => value.BuildAsync(new PakBuildRequest(DefaultOutput, 3), It.IsAny<CancellationToken>()), Times.Once());
    });

    [TestMethod]
    public Task CancelBuildsNothing() => EnqueueAsync(async () =>
    {
        using var fixture = new Fixture();
        fixture.Button = DialogButton.Close;

        var result = await fixture.Workflow.BuildAsync().ConfigureAwait(true);

        _ = result.Should().BeNull();
        fixture.Paks.Verify(value => value.BuildAsync(It.IsAny<PakBuildRequest>(), It.IsAny<CancellationToken>()), Times.Never());
        fixture.Settings.Verify(value => value.SaveSettingAsync(BuildPakWorkflow.OutputKey, It.IsAny<PakOutputSetting>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()), Times.Never());
    });

    private sealed class Fixture : IDisposable
    {
        private readonly Mock<IDialogService> dialogs = new();

        public Fixture()
        {
            this.Session = new TestSession(TestProject.Create(new MockFileSystem()).Context);
            _ = this.Paks.Setup(value => value.Check(It.IsAny<ProjectContext>())).Returns(new PakDependencies([new(PakDependencyCheck.EngineLibrary, EnginePak)], ImmutableArray<PakLibraryRefusal>.Empty));
            _ = this.Paks.Setup(value => value.GetDefaultRequest(It.IsAny<ProjectContext>(), It.IsAny<ProjectSettings>())).Returns(new PakBuildRequest(DefaultOutput, 3));
            _ = this.Paks.Setup(value => value.BuildAsync(It.IsAny<PakBuildRequest>(), It.IsAny<CancellationToken>()))
                .ReturnsAsync(new PakBuildResult(Guid.NewGuid(), OperationStatus.Succeeded, []) { Pak = FileSystemPath.From(DefaultOutput) });
            _ = this.Settings.Setup(value => value.LoadSettingAsync(BuildPakWorkflow.OutputKey, It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .ReturnsAsync(() => this.Stored);
            _ = this.dialogs.Setup(value => value.ShowAsync(It.IsAny<DialogSpec>(), It.IsAny<CancellationToken>()))
                .Returns<DialogSpec, CancellationToken>(async (spec, token) =>
                {
                    this.Shown.Add(spec);
                    return this.Button == DialogButton.Primary && spec.PrimaryAction is { } accept && !await accept(token).ConfigureAwait(true)
                        ? DialogButton.Close
                        : this.Button;
                });
            this.Workflow = new BuildPakWorkflow(this.Session, this.Paks.Object, this.dialogs.Object, this.Folders.Object, new KeptStates(this.Settings.Object));
        }

        public TestSession Session { get; }

        public Mock<IPakBuildService> Paks { get; } = new();

        public Mock<IContentFoldersPane> Folders { get; } = new();

        public Mock<IEditorSettingsManager> Settings { get; } = new();

        public List<DialogSpec> Shown { get; } = [];

        public DialogButton Button { get; set; } = DialogButton.Close;

        public PakOutputSetting? Stored { get; set; }

        public BuildPakWorkflow Workflow { get; }

        public void Dispose() => this.Session.Dispose();
    }
}
