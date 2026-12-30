// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Controls;
using DroidNet.Docking.Demo.Controls;
using DroidNet.Docking.Layouts;
using DryIoc;
using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// Provides a factory for creating views for docks within the docking framework.
/// </summary>
/// <param name="container">The dependency injection container used to resolve view models and other dependencies.</param>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel must be public because the 'ViewModel' property in the View is public")]
public class DockViewFactory(IResolver container) : IDockViewFactory
{
    /// <inheritdoc/>
    public UIElement CreateViewForDock(IDock dock) => dock is CenterDock
        ? new WelcomeView()
        {
            ViewModel = container.Resolve<WelcomeViewModel>(),
        }
        : new DockPanel()
        {
            ViewModel = container.Resolve<Func<IDock, DockPanelViewModel>>()(dock),
        };
}
