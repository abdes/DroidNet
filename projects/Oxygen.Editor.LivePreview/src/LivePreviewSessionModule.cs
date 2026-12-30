// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DryIoc;
using Microsoft.Extensions.Logging;
using Oxygen.Editor.Assets;
using Oxygen.Editor.Assets.Runtime;
using Oxygen.Editor.ContentPipeline.Inspection;
using Oxygen.Editor.ContentPipeline.Mounting;
using Oxygen.Editor.Data;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Documents;
using Oxygen.Editor.LivePreview.Assets;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.LivePreview.Scenes;
using Oxygen.Editor.LivePreview.Session;
using Oxygen.Editor.LivePreview.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.Scenes.Documents;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.LivePreview;

/// <summary>
///     The engine in a project session's scope: the preview of the session's open scene documents, the project's
///     preview session, the runtime status of its assets, Play, the consoles of the preview's engine and of the running
///     game, and the preview settings that apply to them.
/// </summary>
/// <remarks>
///     The project's preview also applies the content-mount changes the Content Explorer confirms, and those of the
///     project's <c>.mounts.json</c> files. The player runs the scenes of the session's project and ends with the
///     session; its problems and log reach Problems and Output.
/// </remarks>
public sealed class LivePreviewSessionModule : IScopeModule<ISessionLayer>
{
    // The preview follows the open scene documents; the preview and Play sessions follow the project session, and the
    // project's mounts follow its .mounts.json files. A console asks its engine for its commands as soon as it runs, so
    // that they are known when somebody types.
    private static readonly Type[] Activated =
    [
        typeof(IScenePreview),
        typeof(PreviewSession),
        typeof(PlaySession),
        typeof(EngineConsoles),
        typeof(MountsFileWatcher),
    ];

    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => Activated;

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        scope.Register<IAssetRuntimeStatusSource, AssetRuntimeStatusSource>(Reuse.Singleton);
        RegisterPreview(scope);
        RegisterPlay(scope);
        RegisterConsoles(scope);
        RegisterPreviewSettings(scope);
    }

    private static void RegisterPreview(IRegistrator scope)
    {
        scope.RegisterDelegate<IScenePreview>(
            resolver => ScenePreviews.Create(
                resolver.Resolve<IEngineService>(),
                resolver.Resolve<OpenDocuments>(),
                resolver.Resolve<DocumentScenes>(),
                resolver.Resolve<IProjectSession>(),
                resolver.Resolve<SceneStructureStore>(),
                resolver.Resolve<ILoggerFactory>(),
                resolver.Resolve<IOperationResultPublisher>(),
                resolver.Resolve<IAssetFeed>()),
            Reuse.Singleton);
        scope.RegisterDelegate(
            resolver => (IInstancedNodeReader)resolver.Resolve<IScenePreview>(), Reuse.Singleton);
        scope.Register<PreviewSession>(Reuse.Singleton);
        scope.RegisterMapping<IContentMountChanges, PreviewSession>();
        scope.Register<MountsFileWatcher>(Reuse.Singleton);
    }

    private static void RegisterPreviewSettings(IRegistrator scope)
    {
        // A dedicated manager owns the session's own database context; preview I/O is serialized by its service.
        scope.Register<IEditorSettingsManager, EditorSettingsManager>(Reuse.Singleton, serviceKey: nameof(PreviewSettingsService));
        scope.RegisterDelegate(
            resolver => new PreviewSettingsService(
                resolver.Resolve<IEngineService>(),
                resolver.Resolve<IEditorSettingsManager>(serviceKey: nameof(PreviewSettingsService)),
                resolver.Resolve<IProjectSession>(),
                resolver.Resolve<IOperationResultPublisher>(),
                resolver.Resolve<IStatusReducer>(),
                resolver.Resolve<ILoggerFactory>(),
                resolver.Resolve<EngineConsoles>().Editor.Catalog),
            Reuse.Singleton);
    }

    private static void RegisterConsoles(IRegistrator scope)
    {
        scope.RegisterDelegate(
            resolver => new EngineConsoles(
                resolver.Resolve<IEngineService>().Commands,
                resolver.Resolve<PlaySession>().Commands,
                TimeProvider.System,
                resolver.Resolve<ILoggerFactory>()),
            Reuse.Singleton);
        scope.RegisterMapping<IEngineLineLog, EngineConsoles>();
    }

    private static void RegisterPlay(IRegistrator scope)
    {
        scope.Register<PlaySettings>(Reuse.Singleton);
        scope.Register<PlaySession>(Reuse.Singleton);
        scope.RegisterMapping<IRuntimeProblemSource, PlaySession>();
        scope.RegisterMapping<IAssetProblemSource, PlaySession>();
        scope.RegisterMapping<IPlayerLog, PlaySession>();
    }
}
