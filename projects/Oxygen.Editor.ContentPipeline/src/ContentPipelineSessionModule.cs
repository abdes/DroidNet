// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DroidNet.Storage;
using DryIoc;
using Microsoft.Extensions.Logging;
using Oxygen.Editor.ContentPipeline.Authoring;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.ContentPipeline.Inspection;
using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.ContentPipeline.Status;
using Oxygen.Editor.Documents;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Scripting;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core.Compatibility;

namespace Oxygen.Editor.ContentPipeline;

/// <summary>
///     The content pipeline in a project session's scope: the project's cook, the pipeline service over it and the ports
///     the service implements, the cook's publication, the mounts of cooked content, material cooks, the unsaved
///     documents a cook reads, the automatic cook, the cook status of the project's assets, their relocation and
///     creation, the session's relocation record, the reference check, the model import records
///     that cannot be read, and the project's files and relocations as
///     documents see them.
/// </summary>
/// <remarks>
///     Each service is created for the session's project, and closing the session cancels its work and disposes it.
/// </remarks>
public sealed class ContentPipelineSessionModule : IScopeModule<ISessionLayer>
{
    // The cook listens to the catalog's changes from the moment the session opens, the kept-change problems and the failed
    // reimports follow every cook of the session, whether or not the Problems pane is shown yet, and the reference check and the search for
    // model import records that cannot be read run when the project opens and after each change of its mounts.
    private static readonly Type[] Activated = [typeof(IAutomaticCookService), typeof(KeptChangeProblems), typeof(ReferenceCheck), typeof(UnreadableModelRecords), typeof(FailedModelReimports)];

    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => Activated;

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        RegisterCook(scope);

        RegisterAssets(scope);

        // The project's files and relocations, as documents see them, in the session's current content mounts.
        scope.Register<IDocumentFiles, ProjectDocumentFiles>(Reuse.Singleton);
        scope.Register<IDocumentRelocations, DocumentRelocationFeed>(Reuse.Singleton);

        // What the instances of the session's scenes contain: the engine that shows the scene keeps what it reads, and
        // the edit checks, the lock rule and the views look it up.
        scope.Register<SceneStructureStore>(Reuse.Singleton);
        scope.RegisterMapping<ISceneStructures, SceneStructureStore>();
    }

    // The cook status of the project's assets, their relocation and creation, the session's relocation record, resolved
    // by undo, redo and paste in every open document, the authored references, and the reference check.
    private static void RegisterAssets(IRegistrator scope)
    {
        scope.RegisterDelegate<IAssetCookStatusReader>(
            resolver => resolver.Resolve<IContentPipelineService>(), Reuse.Singleton);
        scope.Register<IAssetRelocationService, AssetRelocationService>(Reuse.Singleton);
        scope.Register<IAssetAuthoring, AssetAuthoring>(Reuse.Singleton);
        scope.Register<AssetRedirects>(Reuse.Singleton);
        scope.RegisterMapping<IAssetRedirects, AssetRedirects>();
        scope.Register<IAuthoredReferences, AuthoredReferences>(Reuse.Singleton);
        scope.Register<ReferenceCheck>(Reuse.Singleton);
        scope.RegisterMapping<IReferenceCheck, ReferenceCheck>();
        scope.RegisterMapping<IAssetProblemSource, ReferenceCheck>();
        scope.Register<UnreadableModelRecords>(Reuse.Singleton);
        scope.RegisterMapping<IAssetProblemSource, UnreadableModelRecords>();
        scope.Register<FailedModelReimports>(Reuse.Singleton);
        scope.RegisterMapping<IAssetProblemSource, FailedModelReimports>();
    }

    // The cook, the pipeline service over it and the ports the service implements, the cook's publication and the
    // mounts of cooked content.
    private static void RegisterCook(IRegistrator scope)
    {
        scope.Register<ContentCookCoordinator>(Reuse.Singleton);
        scope.RegisterMapping<IContentCookCoordinator, ContentCookCoordinator>();
        scope.RegisterMapping<ICookRunService, ContentCookCoordinator>();
        scope.Register<KeptChangeProblems>(Reuse.Singleton);
        scope.RegisterMapping<IAssetProblemSource, KeptChangeProblems>();
        scope.RegisterDelegate<IContentPipelineService>(
            resolver => new ContentPipelineService(
            resolver.Resolve<IProjectSession>(),
            resolver.Resolve<IContentCookCoordinator>(),
            resolver.Resolve<IProjectCookScopeProvider>(),
            resolver.Resolve<ISceneDescriptorGenerator>(),
            resolver.Resolve<IContentImportManifestBuilder>(),
            resolver.Resolve<IContentImportManifestValidator>(),
            resolver.Resolve<IEngineContentPipelineApi>(),
            resolver.Resolve<INativeCompatibilityService>(EditorNativeCompatibilityService.CookingServiceKey),
            resolver.Resolve<IAtomicFileStore>(),
            resolver.Resolve<CookPublicationService>(),
            resolver.Resolve<IEngineContentPak>(),
            resolver.Resolve<ILoggerFactory>()),
            Reuse.Singleton);
        scope.RegisterDelegate(
            resolver => (IGeometrySurfaceProvider)resolver.Resolve<IContentPipelineService>(), Reuse.Singleton);
        scope.RegisterDelegate(
            resolver => (IScriptLibrary)resolver.Resolve<IContentPipelineService>(), Reuse.Singleton);
        scope.RegisterDelegate(
            resolver => (IMaterialTextures)resolver.Resolve<IContentPipelineService>(), Reuse.Singleton);
        scope.Register<CookPublicationService>(Reuse.Singleton);
        scope.RegisterMapping<ICookPublicationReader, CookPublicationService>();
        scope.RegisterMapping<IPublishedDiagnostics, CookPublicationService>();
        scope.Register<IMaterialCookService, MaterialCookService>(Reuse.Singleton);
        scope.Register<IUnsavedCookInputs, UnsavedCookInputs>(Reuse.Singleton);
        scope.Register<IAutomaticCookService, AutomaticCookService>(Reuse.Singleton);
        scope.Register<Packing.IPakBuildService, Packing.PakBuildService>(Reuse.Singleton);
    }
}
