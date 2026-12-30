// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;

namespace DroidNet.Docking;

/// <summary>
/// Represents a dock that holds only one dockable item, and refuses a second one.
/// </summary>
/// <remarks>
/// <para>
/// The <see cref="SingleItemDock"/> is designed to manage a single dockable entity at a time. This is useful in scenarios where
/// only one main content area or tool window should be displayed within the dock.
/// </para>
/// </remarks>
/// <example>
/// <para>
/// To create a new instance of <see cref="SingleItemDock"/>, use the following code:
/// </para>
/// <code><![CDATA[
/// var singleItemDock = docker.CreateDock<SingleItemDock>();
/// ]]></code>
/// </example>
public partial class SingleItemDock : Dock
{
    /// <summary>
    /// Initializes a new instance of the <see cref="SingleItemDock"/> class.
    /// </summary>
    protected SingleItemDock()
    {
    }

    /// <inheritdoc/>
    internal override bool AcceptsAnother => this.Dockables.Count == 0;

    /// <summary>
    /// Adopts a dockable entity into the dock, which must be empty.
    /// </summary>
    /// <param name="dockable">The dockable entity to adopt.</param>
    /// <param name="position">The position at which to place the dockable entity. The default is <see cref="DockablePlacement.Last"/>.</param>
    /// <exception cref="InvalidOperationException">Thrown when attempting to add a dockable to a <see cref="SingleItemDock"/> that already contains one.</exception>
    public override void AdoptDockable(IDockable dockable, DockablePlacement position = DockablePlacement.Last)
    {
        if (!this.AcceptsAnother)
        {
            throw new InvalidOperationException(
                $"Attempt to add a dockable to a single item dock which already has one ({this.Dockables[0].ViewModel})");
        }

        base.AdoptDockable(dockable, position);
    }
}
