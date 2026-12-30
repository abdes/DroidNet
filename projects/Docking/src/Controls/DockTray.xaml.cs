// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace DroidNet.Docking.Controls;

/// <summary>
/// A custom control to display the collection of dockables in minimized docks
/// as in a side tray.
/// </summary>
[ViewModel(typeof(DockTrayViewModel))]
public sealed partial class DockTray
{
    private const double NameMargin = 4;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockTray"/> class.
    /// </summary>
    public DockTray()
    {
        this.InitializeComponent();
        this.Loading += (_, _) => this.ArrangeNames();
    }

    // The names stand along the edge, with room between them and the docks.
    private void ArrangeNames()
    {
        if (this.ViewModel is not { } viewModel)
        {
            return;
        }

        this.Names.Layout = new StackLayout { Orientation = viewModel.Orientation, Spacing = DockPanel.Gap };
        this.Names.Margin = viewModel.Edge switch
        {
            AnchorPosition.Left => new Thickness(0, 0, NameMargin, 0),
            AnchorPosition.Top => new Thickness(0, 0, 0, NameMargin),
            AnchorPosition.Right => new Thickness(NameMargin, 0, 0, 0),
            _ => new Thickness(0, NameMargin, 0, 0),
        };
    }

    private void OnElementPrepared(ItemsRepeater sender, ItemsRepeaterElementPreparedEventArgs args)
    {
        if (args.Element is TrayButton button && this.ViewModel is { } viewModel)
        {
            button.Edge = viewModel.Edge;
            button.Tag = viewModel.Dockables[args.Index];
            button.Click += this.OnNameClicked;
        }
    }

    private void OnElementClearing(ItemsRepeater sender, ItemsRepeaterElementClearingEventArgs args)
    {
        if (args.Element is TrayButton button)
        {
            button.Click -= this.OnNameClicked;
        }
    }

    private void OnNameClicked(object sender, RoutedEventArgs args)
        => this.ViewModel?.ShowDockableCommand.Execute(((TrayButton)sender).Tag);
}
