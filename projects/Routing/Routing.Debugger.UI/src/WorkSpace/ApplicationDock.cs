// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;

namespace DroidNet.Routing.Debugger.UI.WorkSpace;

/// <summary>
/// Represents a dock that holds only one dockable. Any attempt to add a
/// <see cref="IDockable" /> to it will result in replacing the current one.
/// </summary>
public partial class ApplicationDock : SingleItemDock
{
    /// <summary>
    /// Initializes a new instance of the <see cref="ApplicationDock"/> class.
    /// </summary>
    protected ApplicationDock()
    {
    }

    /// <inheritdoc/>
    public override bool CanMinimize => false;

    /// <inheritdoc/>
    public override bool CanClose => false;

    /// <summary>
    /// Gets or sets the view model of the application, which its route gives. The dock has its dockable when it is set.
    /// </summary>
    public object? ApplicationViewModel
    {
        get => this.Dockables.FirstOrDefault()?.ViewModel;
        set
        {
            ((Dockable)this.Dockables[0]).ViewModel = value;
            this.OnPropertyChanged();
        }
    }
}
