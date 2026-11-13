// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentPipeline.Packing;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.World.Serialization;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Compatibility;
using Oxygen.Managed.Core.Diagnostics;
using static Oxygen.Editor.ContentPipeline.TestSupport.CookScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Packing;

/// <summary>
/// The pak build with the installed PakTool. Only the native tool reaches what PakTool reads beyond its command line, such
/// as a project's <c>.mounts.json</c>, whose library bindings are no source mounts.
/// </summary>
[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class PakBuildTests
{
    private const string Orbit = """
        local Script = oxygen.script {}

        return Script
        """;

    public TestContext TestContext { get; set; } = null!;

    /// <summary>A game that binds a library pak packs its own content above that pak, which it names as a dependency.</summary>
    /// <returns>The asynchronous cooks and pak builds.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task AGameBuildsItsPakAboveABoundLibraryPak()
    {
        var script = AssetPath.Parse("/Scripts/Orbit.oscript");
        using var library = new CookWorkspace([new("Scripts", MountKind.Source, "Scripts")], EngineContentPak.Installed());
        library.WriteText("Scripts/Orbit.lua", Orbit);
        library.Scene.SetReferences(new SceneReferencesData { Scripts = [script] });
        await library.WriteSceneAsync("Scripts/Scenes/Main.oscene.json").ConfigureAwait(false);
        var libraryPak = await library.BuildPakAsync(CreateNativeService(library), this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = libraryPak.Status.Should().Be(OperationStatus.Succeeded, Describe(libraryPak));

        using var game = new CookWorkspace(engineContent: EngineContentPak.Installed());
        game.Activate(game.ProjectContext.WithPakLibraries(("Scripts", libraryPak.Pak!.FullPath)));
        game.Scene.SetReferences(new SceneReferencesData { Scripts = [script] });
        await game.WriteSceneAsync("Content/Scenes/Main.oscene.json").ConfigureAwait(false);

        var pak = await game.BuildPakAsync(CreateNativeService(game), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = pak.Status.Should().Be(OperationStatus.Succeeded, Describe(pak));
        _ = File.Exists(pak.Pak!.FullPath).Should().BeTrue();
        _ = pak.Summary!.DependencyPaks.Select(static path => FileSystemPath.From(path)).Should().EndWith(libraryPak.Pak);
        _ = game.Session.Settings.Pak.Should().NotBeNull("a published build keeps the pak's identity in the project");
    }

    private static string Describe(PakBuildResult result)
        => string.Join(" | ", result.Diagnostics.Select(static issue => $"{issue.Code}: {issue.Message}"));

    private static ContentPipelineService CreateNativeService(CookWorkspace workspace)
    {
        var compatibility = EditorNativeCompatibilityService.ForCooking();
        var api = new ImportToolContentPipelineApi(new EngineContentPipelineToolLocator(), new ContentPipelineProcessRunner(), NullLogger<ImportToolContentPipelineApi>.Instance, compatibility);
        return CreateService(workspace, api, compatibility: compatibility);
    }
}
