// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Scripting;
using Oxygen.Editor.World;
using Oxygen.Editor.World.Components;
using Oxygen.Editor.World.Serialization;
using Oxygen.Managed.Assets.Persistence.LooseCooked;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Compatibility;
using Oxygen.Managed.Core.Diagnostics;
using static Oxygen.Editor.ContentPipeline.TestSupport.CookScenario;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Cooking;

/// <summary>
/// A scene's script slots cook through the native import tool: each script compiles next to its source, and a script
/// sidecar attaches the slots and their values to the cooked scene.
/// </summary>
[TestClass]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed class ScriptCookTests
{
    private const string Move = """
        local Script = oxygen.script {
          params = {
            speed = oxygen.param.float { default = 1, min = 0 },
            target = oxygen.param.node { description = "Node to follow" },
          },
        }

        function Script:on_start()
        end

        return Script
        """;

    private static readonly AssetPath SceneUri = AssetPath.Parse("/Content/Scenes/Main.oscene");
    private static readonly AssetPath MoveScript = AssetPath.Parse("/Content/Player/move.oscript");

    public TestContext TestContext { get; set; } = null!;

    /// <summary>Cooking a scene publishes its script next to the source and the scene with its slot, then reuses both.</summary>
    /// <returns>The asynchronous cook.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task CookCurrentScenePublishesItsScriptsAndSlots()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var slot = AddScriptedNodes(workspace, out var target)
            .WithOverride("speed", ScriptValue.FromFloat(2.5f))
            .WithOverride("target", ScriptValue.FromNode(target.Id));
        await this.WriteSceneAsync(workspace, slot).ConfigureAwait(false);
        var service = CreateNativeService(workspace);

        var result = await service.CookCurrentSceneAsync(SceneUri, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, result.Diagnostics.Select(static issue => issue.Code + ": " + (issue.TechnicalMessage ?? issue.Message))));
        _ = File.Exists(workspace.CookedPath("Content/Player/move.oscript")).Should().BeTrue();
        _ = result.CookedAssets.Should().Contain(static asset => asset.SourceAssetUri == MoveScript);

        // The scene cooks from its generated descriptor, but its recorded source is the authored scene.
        var index = File.OpenRead(Path.Combine(workspace.CookedRoot("Content"), "container.index.bin"));
        await using (index.ConfigureAwait(false))
        {
            var scene = LooseCookedIndex.Read(index).Assets.Single(static asset => string.Equals(asset.VirtualPath, SceneUri.VirtualPath, StringComparison.Ordinal));
            _ = scene.SourcePath.Should().Be("/Content/Scenes/Main.oscene.json");
        }

        var again = await service.CookCurrentSceneAsync(SceneUri, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = again.IsUpToDate.Should().BeTrue(string.Join("; ", again.Diagnostics.Select(static issue => issue.Code + ": " + (issue.TechnicalMessage ?? issue.Message))));

        // Changing only a value recooks the scene; its sidecar finds the reused script in the published content.
        var player = workspace.Scene.RootNodes.Single(static node => string.Equals(node.Metadata.Name, "Player", StringComparison.Ordinal));
        var scripting = player.Components.OfType<ScriptingComponent>().Single();
        scripting.Slots = [scripting.Slots[0].WithOverride("speed", ScriptValue.FromFloat(4f))];
        await workspace.WriteSceneAsync("Content/Scenes/Main.oscene.json").ConfigureAwait(false);
        var edited = await service.CookCurrentSceneAsync(SceneUri, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = edited.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, edited.Diagnostics.Select(static issue => issue.Code + ": " + (issue.TechnicalMessage ?? issue.Message))));
        _ = edited.ReusedAssets.Should().Contain(static asset => asset.SourceAssetUri == MoveScript);
        _ = edited.CookedAssets.Should().Contain(static asset => asset.SourceAssetUri == SceneUri);
    }

    /// <summary>A value the script does not declare fails the cook, pointing at the slot's parameter.</summary>
    /// <returns>The asynchronous cook.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task CookCurrentSceneFailsForAStaleValueAndPointsAtIt()
    {
        using var workspace = new CookWorkspace(engineContent: EngineContentPak.Installed());
        var slot = AddScriptedNodes(workspace, out _).WithOverride("jump_height", ScriptValue.FromFloat(3f));
        await this.WriteSceneAsync(workspace, slot).ConfigureAwait(false);
        var service = CreateNativeService(workspace);

        var result = await service.CookCurrentSceneAsync(SceneUri, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = result.IsPublished.Should().BeFalse();
        var stale = result.Diagnostics.Should().ContainSingle(static issue => issue.Code == "script.sidecar.param_undeclared").Subject;
        _ = stale.Message.Should().Contain("'jump_height'").And.Contain("'Player'");
        _ = stale.SuggestedAction!.Payload["PropertyPath"].Should().Be(new ScriptFieldAddress(slot.Id, "jump_height").ToString());
    }

    /// <summary>
    /// A script from a library pak reports the parameters its cooked descriptor records. A library of scripts is a pak:
    /// a loose library may not hold external scripts, and PakTool seals them.
    /// </summary>
    /// <returns>The asynchronous cook, pak build and inspection.</returns>
    [TestMethod]
    [TestCategory("NativeContent")]
    public async Task ALibraryScriptReportsItsCookedDeclarations()
    {
        var libraryScript = AssetPath.Parse("/Scripts/Player/move.oscript");
        using var library = new CookWorkspace([new("Scripts", MountKind.Source, "Scripts")], EngineContentPak.Installed());
        using var consumer = new CookWorkspace(engineContent: EngineContentPak.Installed());

        // The library's scene uses the script, so the library's cook cooks it.
        library.WriteText("Scripts/Player/move.lua", Move);
        var player = new SceneNode(library.Scene, "Player");
        _ = player.AddComponent(new ScriptingComponent { Name = ScriptingComponent.DefaultName, Slots = [new ScriptSlot { Script = libraryScript, ExecutionOrder = 3 }] });
        library.Scene.RootNodes.Add(player);
        library.Scene.SetEnvironment(new SceneEnvironmentData { PostProcess = new PostProcessEnvironmentData { ExposureMode = ExposureMode.Auto } });
        await library.WriteSceneAsync("Scripts/Scenes/Main.oscene.json").ConfigureAwait(false);

        var pak = await library.BuildPakAsync(CreateNativeService(library), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = pak.Status.Should().Be(OperationStatus.Succeeded, string.Join(" | ", pak.Diagnostics.Select(static issue => $"{issue.Code}: {issue.Message}")));
        var run = library.CookCoordinator.Runs.Should().ContainSingle(static run => run.Request.TargetKind == CookTargetKind.Pak).Subject;
        _ = run.DisplayName.Should().Be(Path.GetFileName(pak.Pak!.FullPath));
        _ = run.State.Should().Be(Oxygen.Editor.ContentPipeline.Cooking.CookRunState.Succeeded);
        _ = run.Messages.Select(static message => message.Text).Should().Contain("Pak built.");
        var context = consumer.ProjectContext.WithPakLibraries(("Scripts", pak.Pak.FullPath));
        consumer.Activate(context);
        consumer.WriteText("Content/Local/own.lua", Move);
        IScriptLibrary service = CreateNativeService(consumer);

        var script = await service.ReadAsync(context, libraryScript, this.TestContext.CancellationToken).ConfigureAwait(false);
        var own = await service.ReadAsync(context, AssetPath.Parse("/Content/Local/own.oscript"), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = script.Should().NotBeNull();
        _ = script!.Origin.Should().Be(ScriptOrigin.Library);
        _ = script.Parameters.Should().Equal(
            new ScriptParameter { Name = "speed", Kind = ScriptParameterKind.FloatParameter, Default = ScriptValue.FromFloat(1f) },
            new ScriptParameter { Name = "target", Kind = ScriptParameterKind.NodeParameter });
        _ = own.Should().BeNull("a script with its source in the project is analyzed from the source");
    }

    private static ContentPipelineService CreateNativeService(CookWorkspace workspace)
    {
        var compatibility = EditorNativeCompatibilityService.ForCooking();
        var api = new ImportToolContentPipelineApi(new EngineContentPipelineToolLocator(), new ContentPipelineProcessRunner(), NullLogger<ImportToolContentPipelineApi>.Instance, compatibility);
        return CreateService(workspace, api, compatibility: compatibility);
    }

    // Writes the Lua source of the script, beside the identity it cooks to, and the node a slot targets.
    private static ScriptSlot AddScriptedNodes(CookWorkspace workspace, out SceneNode target)
    {
        workspace.WriteText(Path.ChangeExtension(MoveScript.VirtualPath[1..], ".lua"), Move);
        target = new SceneNode(workspace.Scene, "Target");
        workspace.Scene.RootNodes.Add(target);
        return new ScriptSlot { Script = MoveScript, ExecutionOrder = 3 };
    }

    private async Task WriteSceneAsync(CookWorkspace workspace, ScriptSlot slot)
    {
        var player = new SceneNode(workspace.Scene, "Player");
        _ = player.AddComponent(new ScriptingComponent { Name = ScriptingComponent.DefaultName, Slots = [slot] });
        workspace.Scene.RootNodes.Add(player);
        workspace.Scene.SetEnvironment(new SceneEnvironmentData { PostProcess = new PostProcessEnvironmentData { ExposureMode = ExposureMode.Auto } });
        this.TestContext.CancellationToken.ThrowIfCancellationRequested();
        await workspace.WriteSceneAsync("Content/Scenes/Main.oscene.json").ConfigureAwait(false);
    }
}
