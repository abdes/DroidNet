// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Docking;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Layouts;
using DroidNet.Mvvm.Converters;
using DryIoc;
using Microsoft.UI.Xaml;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Documents;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// A custom factory to create views for the docks in the docking workspace.
/// </summary>
/// <param name="container">The IoC container to use for resolution of view models and other services.</param>
[SuppressMessage("Microsoft.Performance", "CA1812:Avoid uninstantiated internal classes", Justification = "This class is instantiated by dependency injection.")]
internal sealed class DockViewFactory(IResolver container) : IDockViewFactory
{
    /// <inheritdoc/>
    public UIElement CreateViewForDock(IDock dock)
        => dock is CenterDock
            ? new DocumentAreaView { ViewModel = container.Resolve<DocumentAreaViewModel>() }
            : this.CreatePanel(dock);

    private DockPanel CreatePanel(IDock dock)
    {
        var panel = new DockPanel
        {
            // Its views are those of the window's scope, and not those of the application's converter.
            VmToViewConverter = container.Resolve<ViewModelToView>(),
            ViewModel = container.Resolve<Func<IDock, DockPanelViewModel>>()(dock),
        };

        // A floating dock is outside the window's frame, and the keys of the window's commands work in it too.
        if (dock.State == DockingState.Floating)
        {
            CommandKeyBindings.Attach(panel, container.Resolve<ICommandService>());
        }

        return panel;
    }
}
