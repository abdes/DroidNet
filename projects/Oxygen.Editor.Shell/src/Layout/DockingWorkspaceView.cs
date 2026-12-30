// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Palette;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>
/// A custom control to show the content created by the docker of a <see cref="DockingWorkspaceViewModel"/>.
/// </summary>
[ViewModel(typeof(DockingWorkspaceViewModel))]
public abstract partial class DockingWorkspaceView : ContentControl
{
    private bool commandsBound;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockingWorkspaceView"/> class.
    /// </summary>
    protected DockingWorkspaceView()
    {
        this.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        this.VerticalContentAlignment = VerticalAlignment.Stretch;

        this.Loaded += (_, _) =>
        {
            Debug.Assert(this.ViewModel?.Docks is not null, "the docks should be set by now");
            var binding = new Binding
            {
                Source = this.ViewModel.Docks,
                Path = new PropertyPath(nameof(WorkspaceDocks.Content)),
                Mode = BindingMode.OneWay,
            };
            this.SetBinding(ContentControl.ContentProperty, binding);

            // The workspace is the window's frame: its keys run the window's commands, wherever the focus is in it.
            if (!this.commandsBound && this.ViewModel is { Commands: { } commands, Palette: { } palette })
            {
                CommandKeyBindings.Attach(this, commands);
                PalettePopup.Attach(this, palette);
                this.commandsBound = true;
            }
        };
    }
}
