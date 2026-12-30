// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;

namespace DroidNet.Routing.Debugger.UI.WorkSpace;

/// <summary>
/// A <see cref="Dockable" /> that can be the target of a route navigated to via an <see cref="IRouter" />.
/// </summary>
internal sealed partial class RoutedDockable : Dockable
{
    /// <summary>
    /// Initializes a new instance of the <see cref="RoutedDockable"/> class.
    /// </summary>
    /// <param name="id">A unique identifier for this <see cref="RoutedDockable"/>, which is the outlet of its route.</param>
    internal RoutedDockable(string id)
        : base(id)
    {
    }

    /// <summary>
    /// Gets where the route of this <see cref="RoutedDockable"/> docks it.
    /// </summary>
    internal DockingInfo DeferredDockingInfo { get; private set; }

    /// <summary>
    /// Takes the place and the size that a route gives to this panel.
    /// </summary>
    /// <param name="route">The active route of the panel.</param>
    internal void Follow(IActiveRoute route)
    {
        var parameters = route.Params;
        var (position, anchorId) = parameters.AnchorInfoOrDefault();
        this.DeferredDockingInfo = new DockingInfo
        {
            Position = position,
            AnchorId = anchorId,
            IsMinimized = parameters.FlagIsSet("minimized"),
            Width = parameters.WidthOrDefault(),
            Height = parameters.HeightOrDefault(),
        };
        this.PreferredWidth = this.DeferredDockingInfo.Width;
        this.PreferredHeight = this.DeferredDockingInfo.Height;
    }

    /// <summary>
    /// Contains information about a dockable's docking position and state.
    /// </summary>
    internal readonly record struct DockingInfo
    {
        /// <summary>
        /// Gets the position where the dockable should be anchored.
        /// </summary>
        public required AnchorPosition Position { get; init; }

        /// <summary>
        /// Gets the identifier of the anchor to which the dockable is attached.
        /// </summary>
        public string? AnchorId { get; init; }

        /// <summary>
        /// Gets a value indicating whether the dockable is minimized.
        /// </summary>
        public bool IsMinimized { get; init; }

        /// <summary>
        /// Gets the width, which can be empty.
        /// </summary>
        public required Width Width { get; init; }

        /// <summary>
        /// Gets the height, which can be empty.
        /// </summary>
        public required Height Height { get; init; }
    }
}
