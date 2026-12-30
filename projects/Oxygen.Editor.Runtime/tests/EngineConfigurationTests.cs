// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Managed.Core.Compatibility;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>Checks what the editor starts its engine with, against the installed SDK layout.</summary>
[TestClass]
public sealed class EngineConfigurationTests
{
    /// <summary>Default startup uses the selected SDK regardless of the application's working directory.</summary>
    [TestMethod]
    public void DefaultsUseInstalledSdkAndDoNotPersistMachinePaths()
    {
        using var fixture = new Fixture();
        var settings = new EngineStartupSettings();
        settings.Engine.PathFinder.EngineRootPath = fixture.Root;
        var config = NativeEngineSession.CreateConfig(settings, fixture.Workspace, fixture.RuntimeLibrary);
        _ = config.Engine.PathFinder.ShaderLibraryPath.Should().Be(fixture.Archive);
        _ = config.Engine.PathFinder.EngineContentPakPath.Should().Be(fixture.Installation.EngineContentPakPath);
        _ = settings.Engine.PathFinder.ShaderLibraryPath.Should().BeNull();
    }

    /// <summary>An explicit development archive keeps its native path-resolution semantics.</summary>
    [TestMethod]
    public void ExplicitArchiveIsKept()
    {
        using var fixture = new Fixture();
        var settings = new EngineStartupSettings();
        settings.Engine.PathFinder.ShaderLibraryPath = "custom/engine.bin";
        var config = NativeEngineSession.CreateConfig(settings, fixture.Workspace, fixture.RuntimeLibrary);
        _ = config.Engine.PathFinder.ShaderLibraryPath.Should().Be("custom/engine.bin");
    }

    /// <summary>Source mounts reach the native path finder by name, so external scripts resolve their mount paths.</summary>
    [TestMethod]
    public void SourceMountsReachTheNativeConfigByName()
    {
        using var fixture = new Fixture();
        var settings = new EngineStartupSettings();
        settings.Engine.PathFinder.SourceMounts["Content"] = @"C:\Project\Content";
        var config = NativeEngineSession.CreateConfig(settings, fixture.Workspace, fixture.RuntimeLibrary);
        _ = config.Engine.PathFinder.SourceMounts.Should().ContainSingle()
            .Which.Should().Be(new KeyValuePair<string, string>("Content", @"C:\Project\Content"));
    }

    /// <summary>The editor sends its engine commands, and the engine keeps its files in the workspace that it is given.</summary>
    [TestMethod]
    public void EngineTakesCommandsAndHasItsWorkspace()
    {
        using var fixture = new Fixture();
        var config = NativeEngineSession.CreateConfig(new EngineStartupSettings(), fixture.Workspace, fixture.RuntimeLibrary);
        _ = config.RemoteControl.Should().BeTrue();
        _ = config.Engine.ApplicationName.Should().Be("Oxygen Editor");
        _ = config.Engine.PathFinder.Workspace.Should().Be(fixture.Workspace);
    }

    /// <summary>An incomplete SDK fails startup instead of silently running an empty shader cache.</summary>
    [TestMethod]
    public void MissingInstalledArchiveReportsItsExactPath()
    {
        using var fixture = new Fixture();
        File.Delete(fixture.Archive);
        Action configure = () => _ = NativeEngineSession.CreateConfig(new EngineStartupSettings(), fixture.Workspace, fixture.RuntimeLibrary);
        _ = configure.Should().Throw<FileNotFoundException>().Which.FileName.Should().Be(fixture.Archive);
    }

    private sealed class Fixture : IDisposable
    {
        private readonly DirectoryInfo directory = Directory.CreateTempSubdirectory("OxygenShaderConfiguration-");

        public Fixture()
        {
            this.Installation = new(Path.Combine(this.Root, "Editor"), Path.Combine(this.Root, "Engine"), EditorNativeCompatibilityService.CurrentConfiguration);
            Directory.CreateDirectory(Path.GetDirectoryName(this.Archive)!);
            File.WriteAllBytes(this.Archive, []);
        }

        public string Root => this.directory.FullName;

        public string Workspace => Path.Combine(this.Root, "Workspace");

        public EditorNativeInstallation Installation { get; }

        public string Archive => this.Installation.ShaderLibraryPath;

        public string RuntimeLibrary => Path.Combine(this.Installation.EngineRoot, "bin", Path.GetFileName(NativeArtifactInventory.RuntimeId(EditorNativeCompatibilityService.CurrentConfiguration)));

        public void Dispose() => this.directory.Delete(recursive: true);
    }
}
