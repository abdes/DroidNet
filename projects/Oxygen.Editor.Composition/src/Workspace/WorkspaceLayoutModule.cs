// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DroidNet.Docking;
using DryIoc;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Layout;

namespace Oxygen.Editor.Workspace;

/// <summary>The layouts of a workspace window: the first one of each kind of document, and the project they are kept for.</summary>
public sealed class WorkspaceLayoutModule : IScopeModule<IWindowLayer>
{
    /// <summary>The outlet of the documents, in the center of the window.</summary>
    internal const string DocumentOutlet = "renderer";

    /// <summary>The path of the documents in their outlet.</summary>
    internal const string DocumentPath = "dx";

    /// <summary>Gets the first layout of scenes. A document that has no layout of its own uses it.</summary>
    public static WorkspacePreset Scene { get; } = new(
        "scene",
        [
            new PresetPanel("se", AnchorPosition.Right) { Width = 350 },
            new PresetPanel("content", AnchorPosition.Bottom) { Height = 340 },
            new PresetPanel("props", AnchorPosition.Bottom) { Of = "se" },
            new PresetPanel("log", AnchorPosition.With) { Of = "content" },
            new PresetPanel("cook", AnchorPosition.With) { Of = "content" },
            new PresetPanel("problems", AnchorPosition.With) { Of = "content" },
            new PresetPanel("inspect", AnchorPosition.With) { Of = "content" },
        ]);

    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => [];

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        scope.RegisterDelegate(
            static resolver =>
            {
                var project = resolver.Resolve<IProjectSession>().Context;
                return new WorkspaceLayoutContext(project.SettingsScope, project.ProjectId, $"{DocumentOutlet}:{DocumentPath}", [Scene]);
            },
            Reuse.Singleton);
    }
}
