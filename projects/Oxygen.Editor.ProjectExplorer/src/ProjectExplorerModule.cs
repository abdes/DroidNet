// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DryIoc;
using Oxygen.Editor.ProjectExplorer.Projects;
using Oxygen.Editor.ProjectExplorer.Templates;
using Oxygen.Editor.ProjectExplorer.ViewModels;
using Oxygen.Editor.ProjectExplorer.Views;

namespace Oxygen.Editor.ProjectExplorer;

/// <summary>
///     The Project Explorer in the editor scope: its templates, its project service, and the view models and views of
///     its pages.
/// </summary>
public sealed class ProjectExplorerModule : IScopeModule<IApplicationLayer>
{
    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => [];

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);

        // Whoever needs templates gets the universal source, which passes on to the specific ones. Name each specific
        // source here: it is registered as itself, so nobody receives it as the source of all templates.
        scope.Register<LocalTemplatesSource>(Reuse.Singleton);
        scope.RegisterDelegate<ITemplatesSource>(
            static resolver => new UniversalTemplatesSource([resolver.Resolve<LocalTemplatesSource>()]),
            Reuse.Singleton);
        scope.Register<ITemplatesService, TemplatesService>(Reuse.Transient);

        scope.Register<IProjectExplorerService, ProjectExplorerService>(Reuse.Singleton);

        scope.Register<MainViewModel>(Reuse.Transient);
        scope.Register<MainView>(Reuse.Transient);
        scope.Register<HomeViewModel>(Reuse.Transient);
        scope.Register<HomeView>(Reuse.Transient);
        scope.Register<NewProjectViewModel>(Reuse.Transient);
        scope.Register<NewProjectView>(Reuse.Transient);
        scope.Register<OpenProjectViewModel>(Reuse.Transient);
        scope.Register<OpenProjectView>(Reuse.Transient);
    }
}
