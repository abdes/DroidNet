// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DryIoc;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Layout;

namespace Oxygen.Editor.Workspace;

/// <summary>Tells the layouts of a workspace window which ones there are at first, and the project they are kept for.</summary>
public sealed class WorkspaceLayoutModule : IScopeModule<IWindowLayer>
{
    /// <summary>The outlet of the documents, in the center of the window.</summary>
    internal const string DocumentOutlet = "renderer";

    /// <summary>The path of the documents in their outlet.</summary>
    internal const string DocumentPath = "dx";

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
                return new WorkspaceLayoutContext(project.SettingsScope, project.ProjectId, $"{DocumentOutlet}:{DocumentPath}", FirstLayouts.All);
            },
            Reuse.Singleton);
    }
}
