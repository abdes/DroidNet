// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using Oxygen.Editor.ContentExplorer;
using Oxygen.Editor.CookedInspector;
using Oxygen.Editor.Cooking;
using Oxygen.Editor.MaterialEditor;
using Oxygen.Editor.ModelEditor;
using Oxygen.Editor.Output;
using Oxygen.Editor.Problems;
using Oxygen.Editor.SceneExplorer;
using Oxygen.Editor.SceneInspector;
using Oxygen.Editor.Shell.Layout;

namespace Oxygen.Editor.Workspace;

/// <summary>
/// The panels of a workspace as nobody has arranged them yet, for each kind of document: in a new installation, in a new project,
/// and after a reset. They are all here, and nothing else says where a panel stands at first.
/// </summary>
public static class FirstLayouts
{
    /// <summary>Gets the layout of scenes. A document that has no layout of its own uses it.</summary>
    public static WorkspacePreset Scene { get; } = new(
        "scene",
        [
            new PresetPanel(SceneExplorerModule.PanelId, AnchorPosition.Right) { Width = 350 },
            new PresetPanel(SceneInspectorModule.PanelId, AnchorPosition.Bottom) { Of = SceneExplorerModule.PanelId },
            .. CreateBottomPanels(),
        ]);

    /// <summary>Gets the layout of materials. The Scene Explorer and Properties show nothing of a material.</summary>
    public static WorkspacePreset Material { get; } = new(MaterialEditorProvider.LayoutName, [.. CreateBottomPanels()]);

    /// <summary>Gets the layout of models. The Scene Explorer and Properties show the active model as they show a scene.</summary>
    public static WorkspacePreset Model { get; } = Scene with { Name = ModelEditorProvider.LayoutName };

    /// <summary>Gets the layouts of all kinds. The first one is also for the kinds that name none.</summary>
    public static IReadOnlyList<WorkspacePreset> All { get; } = [Scene, Material, Model];

    // The tabs along the bottom, which serve every kind of document.
    private static PresetPanel[] CreateBottomPanels()
        =>
        [
            new(ContentExplorerModule.PanelId, AnchorPosition.Bottom) { Height = 340 },
            new(OutputModule.PanelId, AnchorPosition.With) { Of = ContentExplorerModule.PanelId },
            new(CookingModule.PanelId, AnchorPosition.With) { Of = ContentExplorerModule.PanelId },
            new(ProblemsModule.PanelId, AnchorPosition.With) { Of = ContentExplorerModule.PanelId },
            new(CookedInspectorModule.PanelId, AnchorPosition.With) { Of = ContentExplorerModule.PanelId },
        ];
}
