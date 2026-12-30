// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Layouts;

/// <summary>
/// Defines a factory interface for creating views for docks.
/// </summary>
/// <remarks>
/// Implementing this interface allows you to create custom views for docks within a docking framework.
/// This is particularly useful for dynamically generating UI elements based on the state and type of the dock.
/// </remarks>
public interface IDockViewFactory
{
    /// <summary>
    /// Creates the <see cref="UIElement">UI representation</see> for a <see cref="IDock">dock</see>.
    /// </summary>
    /// <param name="dock">The dock object for which a <see cref="UIElement"/> needs to be created.</param>
    /// <returns>
    /// A <see cref="UIElement"/> for the dock, which can be placed into the docking workspace visual tree.
    /// </returns>
    /// <remarks>
    /// A layout asks once for each dock, and keeps the view as long as the dock exists.
    /// </remarks>
    public UIElement CreateViewForDock(IDock dock);
}
