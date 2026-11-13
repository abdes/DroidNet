// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets;
using Oxygen.Managed.Assets.Persistence;
using Oxygen.Managed.Assets.Persistence.Pak;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentPipeline.Unit.Tests.Packing;

/// <summary>The pak build's check of a project's resolved mount table, before anything runs.</summary>
[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class PakDependencyCheckTests
{
    private const string Root = @"C:\Racer";
    private static readonly FileSystemPath EnginePak = FileSystemPath.From(@"C:\Oxygen\share\oxygen\engine.pak");

    private readonly MockFileSystem files = new();

    /// <summary>Library paks are the dependencies, lowest first, above the engine content pak.</summary>
    [TestMethod]
    public void LibraryPaksAreTheDependenciesLowestFirst()
    {
        this.WriteFile(@"C:\Share\Vehicles.pak", CookedLibraryFixture.Pak("Vehicles", "/Vehicles/Paint.omat"));
        this.WriteFile(@"C:\Share\Props.pak", CookedLibraryFixture.Pak("Props", "/Props/Crate.omat"));
        var project = this.Open(("Vehicles", @"C:/Share/Vehicles.pak"), ("Props", @"C:/Share/Props.pak"));

        var check = PakDependencyCheck.Check(project, EnginePak);

        _ = check.IsRefused.Should().BeFalse();
        _ = check.Paks.Should().Equal(
            new PakDependency(PakDependencyCheck.EngineLibrary, EnginePak),
            new PakDependency("Vehicles", FileSystemPath.From(@"C:\Share\Vehicles.pak")),
            new PakDependency("Props", FileSystemPath.From(@"C:\Share\Props.pak")));
    }

    /// <summary>A project without libraries depends on the engine content pak only.</summary>
    [TestMethod]
    public void AProjectWithoutLibrariesDependsOnTheEnginePak()
    {
        var check = PakDependencyCheck.Check(this.Open(), EnginePak);

        _ = check.Refusals.Should().BeEmpty();
        _ = check.Paks.Should().ContainSingle().Which.Should().Be(new PakDependency(PakDependencyCheck.EngineLibrary, EnginePak));
    }

    /// <summary>A library bound to a loose cooked root refuses the build.</summary>
    [TestMethod]
    public void ALooseLibraryRefusesTheBuild()
    {
        this.WriteFile(@"D:\Share\Interiors\container.index.bin", CookedLibraryFixture.LooseIndex("/Interiors/Sofa.omat"));
        var project = this.Open(("Interiors", "D:/Share/Interiors"));

        var refusal = PakDependencyCheck.Check(project, EnginePak).Refusals.Should().ContainSingle().Subject;

        _ = refusal.Should().Be(new PakLibraryRefusal(
            "Interiors",
            PakLibraryRefusalReason.LooseRoot,
            FileSystemPath.From(@"D:\Share\Interiors"),
            PakBuildDiagnosticCodes.DependencyNotPak,
            refusal.Message));
    }

    /// <summary>A library bound to a library project's <c>.cooked</c> folder refuses the build, naming that folder.</summary>
    [TestMethod]
    public void ALibraryProjectsCookedFolderRefusesTheBuild()
    {
        this.PublishLibraryProject(@"C:\Studio\Vehicles\.cooked", "Vehicles", "/Vehicles/Paint.omat");
        var project = this.Open(("Vehicles", "C:/Studio/Vehicles/.cooked"));

        var refusal = PakDependencyCheck.Check(project, EnginePak).Refusals.Should().ContainSingle().Subject;

        _ = refusal.Reason.Should().Be(PakLibraryRefusalReason.LibraryProject);
        _ = refusal.Code.Should().Be(PakBuildDiagnosticCodes.DependencyNotPak);
        _ = refusal.Location.Should().Be(FileSystemPath.From(@"C:\Studio\Vehicles\.cooked"));
    }

    /// <summary>Every library that is not a pak is listed, in priority order, and usable paks are still named.</summary>
    [TestMethod]
    public void EveryLooseLibraryIsListed()
    {
        this.WriteFile(@"C:\Share\Props.pak", CookedLibraryFixture.Pak("Props", "/Props/Crate.omat"));
        this.WriteFile(@"D:\Share\Interiors\container.index.bin", CookedLibraryFixture.LooseIndex("/Interiors/Sofa.omat"));
        this.PublishLibraryProject(@"C:\Studio\Vehicles\.cooked", "Vehicles", "/Vehicles/Paint.omat");
        var project = this.Open(("Vehicles", "C:/Studio/Vehicles/.cooked"), ("Props", "C:/Share/Props.pak"), ("Interiors", "D:/Share/Interiors"));

        var check = PakDependencyCheck.Check(project, EnginePak);

        _ = check.Refusals.Select(static refusal => refusal.Library).Should().Equal("Vehicles", "Interiors");
        _ = check.Paks.Select(static pak => pak.Library).Should().Equal(PakDependencyCheck.EngineLibrary, "Props");
    }

    /// <summary>A placeholder library that no <c>.mounts.json</c> binds refuses the build with its own finding.</summary>
    [TestMethod]
    public void AnUnboundLibraryRefusesWithItsFinding()
    {
        var project = this.Open([new ProjectMount("Vehicles", MountKind.Cooked)]);

        var refusal = PakDependencyCheck.Check(project, EnginePak).Refusals.Should().ContainSingle().Subject;

        _ = refusal.Reason.Should().Be(PakLibraryRefusalReason.Unavailable);
        _ = refusal.Code.Should().Be(MountCodes.Unbound);
        _ = refusal.Location.Should().BeNull();
    }

    /// <summary>A library bound to a pak that does not exist refuses the build with its own finding.</summary>
    [TestMethod]
    public void AMissingLibraryPakRefusesWithItsFinding()
    {
        var project = this.Open(("Vehicles", "C:/Share/Vehicles.pak"));

        var refusal = PakDependencyCheck.Check(project, EnginePak).Refusals.Should().ContainSingle().Subject;

        _ = refusal.Reason.Should().Be(PakLibraryRefusalReason.Unavailable);
        _ = refusal.Code.Should().Be(MountCodes.FolderMissing);
        _ = refusal.Location.Should().Be(FileSystemPath.From(@"C:\Share\Vehicles.pak"));
    }

    /// <summary>A library pak whose requirements no lower mount provides is invalid and refuses the build with its finding.</summary>
    [TestMethod]
    public void AnInvalidLibraryPakRefusesWithItsFinding()
    {
        using (var stream = new MemoryStream())
        {
            PakFixture.Write(stream, new PakDocument(1, Guid.CreateVersion7(), new string('0', 64), [new PakAssetEntry(AssetKey.FromVirtualPath("/Props/Crate.omat"), (byte)AssetType.Material, "/Props/Crate.omat", 0, 0)])
            {
                Library = "Props",
                Dependencies = [new LibraryDependency("Vehicles", [new LibraryRequirement(IsTexture: false, AssetKey.FromVirtualPath("/Vehicles/Paint.omat"), (byte)AssetType.Material)])],
            });
            this.WriteFile(@"C:\Share\Props.pak", stream.ToArray());
        }

        var project = this.Open(("Props", "C:/Share/Props.pak"));

        var refusal = PakDependencyCheck.Check(project, EnginePak).Refusals.Should().ContainSingle().Subject;

        _ = project.CookedMounts.Single().State.Should().Be(MountState.Invalid);
        _ = refusal.Reason.Should().Be(PakLibraryRefusalReason.Unavailable);
        _ = refusal.Code.Should().Be(MountCodes.CookedDependencyMissing);
    }

    private ProjectContext Open(params (string Name, string Location)[] libraries)
    {
        _ = this.files.Directory.CreateDirectory(Root);
        if (libraries.Length > 0)
        {
            _ = TestProject.BindMounts(this.files, FileSystemPath.From(Root), libraries);
        }

        return this.Open([.. libraries.Select(static library => new ProjectMount(library.Name, MountKind.Cooked))]);
    }

    private ProjectContext Open(IReadOnlyList<ProjectMount> libraries)
        => TestProject.Create(this.files, Root, [new ProjectMount(TestProject.ContentMount, MountKind.Source, TestProject.ContentMount), .. libraries]).Context;

    private void WriteFile(string path, byte[] bytes)
    {
        _ = this.files.Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        this.files.File.WriteAllBytes(path, bytes);
    }

    // Publishes one generation of a library project's root, as its cook does; the head moves last.
    private void PublishLibraryProject(string cooked, string root, params string[] assets)
    {
        var generation = Guid.CreateVersion7();
        this.WriteFile(Path.Combine(cooked, "generations", generation.ToString("N"), "container.index.bin"), CookedLibraryFixture.LooseIndex(assets));
        foreach (var (path, bytes) in CookedLibraryFixture.Publication((root, generation)).OrderBy(static file => string.Equals(file.Key, CookPublicationFormat.HeadFileName, StringComparison.Ordinal)))
        {
            this.WriteFile(Path.Combine(cooked, path.Replace('/', '\\')), bytes);
        }
    }
}
