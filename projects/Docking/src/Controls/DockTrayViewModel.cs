// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.Input;
using DroidNet.Docking.Workspace;
using Microsoft.UI.Xaml.Controls;

namespace DroidNet.Docking.Controls;

/// <summary>
/// The ViewModel for a docking tray control.
/// </summary>
/// <param name="tray">The tray group that this ViewModel shows.</param>
/// <remarks>
/// It is made for one layout. When the docks in the tray change, a new layout has a new tray.
/// </remarks>
public partial class DockTrayViewModel(TrayGroup tray)
{
    /// <summary>
    /// Gets the direction in which the names stand beside each other.
    /// </summary>
    public Orientation Orientation { get; } = tray.Orientation == DockGroupOrientation.Vertical ? Orientation.Vertical : Orientation.Horizontal;

    /// <summary>
    /// Gets the edge of the window that the tray is at.
    /// </summary>
    public AnchorPosition Edge { get; } = tray.Position;

    /// <summary>
    /// Gets the dockables in the tray, in the order of their docks.
    /// </summary>
    public IReadOnlyList<IDockable> Dockables { get; } = tray.Docks.SelectMany(dock => dock.Dockables).ToList();

    /// <summary>
    /// Shows a dockable in its place again.
    /// </summary>
    /// <param name="dockable">The dockable item to show.</param>
    [RelayCommand]
    private Task ShowDockableAsync(IDockable dockable) => tray.Docker.ShowAsync(dockable);
}
