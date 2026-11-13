// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Aura.Dialogs;
using Moq;
using Oxygen.Editor.ContentExplorer.Packing;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentExplorer.Tests;

/// <summary>The Build pak dialog's two choices and what it lists.</summary>
[TestClass]
public sealed class BuildPakViewModelTests
{
    private const string Output = @"C:\Racer\.build\paks\Racer.pak";

    private static readonly IReadOnlyList<PakDependency> Paks =
    [
        new(PakDependencyCheck.EngineLibrary, FileSystemPath.From(@"C:\SDK\share\oxygen\engine.pak")),
        new("Vehicles", FileSystemPath.From(@"D:\Share\Vehicles.pak")),
    ];

    private readonly Mock<IDialogService> dialogs = new();

    /// <summary>The dialog starts from the request it is given and lists the dependency paks, lowest first.</summary>
    [TestMethod]
    public void StartsFromTheRequestAndListsTheDependencies()
    {
        var model = this.Create(new PakBuildRequest(Output, 8), isFirstBuild: false);

        _ = model.OutputPath.Should().Be(Output);
        _ = model.ContentVersion.Should().Be("8");
        _ = model.VersionNote.Should().StartWith("One more than the last build");
        _ = model.Subtitle.Should().StartWith("Racer");
        _ = model.Dependencies.Should().Equal(new BuildPakDependency("Engine", @"C:\SDK\share\oxygen\engine.pak"), new BuildPakDependency("Vehicles", @"D:\Share\Vehicles.pak"));
    }

    /// <summary>A first build says the version starts the project's builds.</summary>
    [TestMethod]
    public void AFirstBuildSaysSo()
        => _ = this.Create(new PakBuildRequest(Output, 1), isFirstBuild: true).VersionNote.Should().StartWith("The project's first build");

    /// <summary>Valid choices make the request.</summary>
    [TestMethod]
    public void ValidChoicesMakeTheRequest()
    {
        var model = this.Create(new PakBuildRequest(Output, 1), isFirstBuild: true);
        model.OutputPath = @"E:\Ship\Racer.pak";
        model.ContentVersion = "65535";

        _ = model.Validate().Should().BeTrue();

        _ = model.Request.Should().Be(new PakBuildRequest(@"E:\Ship\Racer.pak", ushort.MaxValue));
        _ = model.Error.Should().BeEmpty();
    }

    /// <summary>An output that is not a full path ending in .pak is refused.</summary>
    /// <param name="output">The typed output.</param>
    [TestMethod]
    [DataRow("")]
    [DataRow(@"Racer.pak")]
    [DataRow(@"C:\Racer\Racer.zip")]
    public void AnOutputThatIsNotAFullPakPathIsRefused(string output)
    {
        var model = this.Create(new PakBuildRequest(Output, 1), isFirstBuild: true);
        model.OutputPath = output;

        _ = model.Validate().Should().BeFalse();

        _ = model.Request.Should().BeNull();
        _ = model.Error.Should().Contain(".pak");
    }

    /// <summary>A content version that is not a 16-bit whole number is refused.</summary>
    /// <param name="version">The typed version.</param>
    [TestMethod]
    [DataRow("")]
    [DataRow("-1")]
    [DataRow("65536")]
    [DataRow("1.5")]
    public void AVersionOutsideItsRangeIsRefused(string version)
    {
        var model = this.Create(new PakBuildRequest(Output, 1), isFirstBuild: true);
        model.ContentVersion = version;

        _ = model.Validate().Should().BeFalse();

        _ = model.Request.Should().BeNull();
        _ = model.Error.Should().Contain("65535");
    }

    /// <summary>Browse picks the output in the folder of the current one, and a cancelled pick keeps it.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task BrowsePicksTheOutput()
    {
        _ = this.dialogs.SetupSequence(value => value.PickSaveFileAsync(It.IsAny<FileSavePickerSpec>(), It.IsAny<CancellationToken>()))
            .ReturnsAsync(@"E:\Ship\Racer.pak")
            .ReturnsAsync((string?)null);
        var model = this.Create(new PakBuildRequest(Output, 1), isFirstBuild: true);

        await model.BrowseCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);
        await model.BrowseCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        _ = model.OutputPath.Should().Be(@"E:\Ship\Racer.pak");
        this.dialogs.Verify(value => value.PickSaveFileAsync(It.Is<FileSavePickerSpec>(spec => spec.SuggestedStartFolder == @"C:\Racer\.build\paks" && spec.SuggestedFileName == "Racer.pak"), It.IsAny<CancellationToken>()), Times.Once());
    }

    private BuildPakViewModel Create(PakBuildRequest request, bool isFirstBuild)
        => new("Racer", request, isFirstBuild, Paks, this.dialogs.Object);
}
