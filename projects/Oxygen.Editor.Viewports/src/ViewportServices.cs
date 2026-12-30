// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Config;
using DroidNet.Documents;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.LivePreview.Scenes;
using Oxygen.Editor.LivePreview.Settings;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.World;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Viewports;

/// <summary>
/// What the document editors that show a scene share to draw it: they create their viewports here, and outline their
/// selection in the engine's views, without reaching the engine themselves.
/// </summary>
/// <param name="engine">The embedded engine, whose views the viewports draw.</param>
/// <param name="preview">Tells when the engine shows a document's scene, which is when it can draw it.</param>
/// <param name="previewSettings">The project's preview preferences, which the toolbar's Settings flyout edits.</param>
/// <param name="engineSettings">The engine's startup settings, whose log verbosity the Settings flyout edits.</param>
/// <param name="operationResults">Publishes what the engine refuses or fails.</param>
/// <param name="statusReducer">Reduces the published results into the status bar.</param>
/// <param name="loggerFactory">The optional logger factory.</param>
/// <param name="consoles">The consoles of the session's engines; without them, no editor leads to the engine's variables.</param>
public sealed partial class ViewportServices(
    IEngineService engine,
    IScenePreview preview,
    PreviewSettingsService previewSettings,
    ISettingsService<IEngineStartupSettings> engineSettings,
    IOperationResultPublisher operationResults,
    IStatusReducer statusReducer,
    ILoggerFactory? loggerFactory = null,
    EngineConsoles? consoles = null)
{
    private readonly ILogger logger = loggerFactory?.CreateLogger<ViewportServices>() ?? NullLogger<ViewportServices>.Instance;

    /// <summary>Creates a viewport that draws a document's scene when the engine shows it.</summary>
    /// <param name="document">The document whose scene the viewport draws.</param>
    /// <returns>The viewport's view model; its owner disposes it.</returns>
    public ViewportViewModel CreateViewport(DocumentId document)
        => new(document, engine, operationResults, statusReducer, loggerFactory, preview);

    /// <summary>Creates what the toolbar's Settings flyout edits: the preview preferences, shared by every editor.</summary>
    /// <param name="engineVariables">The editor's way to the engine's variables, if it has one.</param>
    /// <returns>The flyout's view model.</returns>
    /// <remarks>The preferences are restored first, so they reach the engine once it runs.</remarks>
    public PreviewSettingsViewModel CreatePreviewSettings(EngineVariablesAccess? engineVariables = null)
    {
        _ = previewSettings.EnsureRestoredAsync();
        return new PreviewSettingsViewModel(previewSettings, engineSettings) { EngineVariables = engineVariables };
    }

    /// <summary>Creates an editor's way to the variables of the engine that draws its viewports.</summary>
    /// <param name="show">Shows the variables in the editor's window: only the changed ones, or as they were left.</param>
    /// <returns>The way, which its owner disposes, or <see langword="null"/> when the session has no consoles.</returns>
    public EngineVariablesAccess? CreateEngineVariables(Func<bool, Task> show)
        => consoles is null ? null : new EngineVariablesAccess(consoles, show);

    /// <summary>Outlines a document's selection in the engine's views; only the shown document's scene renders.</summary>
    /// <param name="document">The document whose selection it is.</param>
    /// <param name="nodes">The selected nodes.</param>
    /// <param name="activeNode">The selection's primary node, outlined as active.</param>
    /// <param name="scope">What a failure is reported against.</param>
    /// <returns>A task that completes when the engine took the outline, refused it or failed.</returns>
    public async Task OutlineSelectionAsync(DocumentId document, IReadOnlyList<NodeReference> nodes, NodeReference? activeNode, AffectedScope scope)
    {
        ArgumentNullException.ThrowIfNull(nodes);
        try
        {
            if (!await engine.SetSelectionOutlineAsync(nodes, activeNode).ConfigureAwait(true))
            {
                this.LogSelectionOutlineRejected(document);
            }
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            operationResults.Publish(new OperationResult
            {
                OperationId = Guid.NewGuid(),
                OperationKind = RuntimeOperationKinds.SelectionOutline,
                Status = OperationStatus.Failed,
                Severity = DiagnosticSeverity.Warning,
                Title = "Selection outline failed",
                Message = "The runtime could not outline the selection.",
                AffectedScope = scope,
                CompletedAt = DateTimeOffset.UtcNow,
            });
        }
    }

    /// <summary>
    /// Shows no transform gizmo in the engine's views, as a viewing pane wants: a document that edits nothing has no
    /// gizmo, whatever another document showed before it.
    /// </summary>
    /// <param name="document">The document that shows no gizmo.</param>
    /// <returns>A task that completes when the engine took the request, refused it or failed.</returns>
    public async Task HideTransformGizmoAsync(DocumentId document)
    {
        var none = new RuntimeTransformGizmo(RuntimeTransformTool.Select, RuntimeTransformSpace.World, default, [], ActiveNode: null, DisplayScale: 1f);
        try
        {
            if (!await engine.SetTransformGizmoAsync(none).ConfigureAwait(true))
            {
                this.LogTransformGizmoRejected(document);
            }
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            this.LogTransformGizmoFailed(document, ex);
        }
    }
}
