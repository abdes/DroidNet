// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Demo.Controls;

/// <summary>
/// Provides a view model for displaying information about a dockable entity.
/// </summary>
/// <param name="dockable">The dockable entity to provide information about.</param>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel must be public because the 'ViewModel' property in the View is public")]
public class DockableInfoViewModel(IDockable dockable)
{
    /// <summary>
    /// Gets the unique identifier of the dockable entity.
    /// </summary>
    public string DockableId => dockable.Id;

    /// <summary>
    /// Gets the unique identifier of the dock that owns the dockable entity.
    /// </summary>
    public string DockId => dockable.Owner?.Id.ToString() ?? string.Empty;

    /// <summary>
    /// Gets the group information of the dock that owns the dockable entity.
    /// </summary>
    public string GroupInfo => (dockable.Owner as Dock)?.GroupInfo ?? string.Empty;
}
