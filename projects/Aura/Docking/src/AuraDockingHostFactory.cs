// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Drag;
using DroidNet.Aura.Windowing;
using DroidNet.Coordinates;
using DroidNet.Hosting.WinUI;
using Microsoft.Extensions.Logging;
using Microsoft.UI;
using Microsoft.UI.Xaml;

namespace DroidNet.Aura.Docking;

/// <summary>
/// Makes the main host of a docker in a window that Aura manages. The application needs one host for each docker.
/// </summary>
/// <param name="hosting">The hosting context, which has the dispatcher of the UI thread.</param>
/// <param name="windowFactory">Makes the windows of floating docks.</param>
/// <param name="windowManager">Knows all windows, and where they are.</param>
/// <param name="spatialMapperFactory">Converts between the coordinates of tabs, windows and the screen.</param>
/// <param name="dragVisuals">Shows what is dragged under the mouse.</param>
/// <param name="loggerFactory">The logger factory, if the application has one.</param>
public sealed class AuraDockingHostFactory(
    HostingContext hosting,
    IWindowFactory windowFactory,
    IWindowManagerService windowManager,
    SpatialMapperFactory spatialMapperFactory,
    IDragVisualService dragVisuals,
    ILoggerFactory? loggerFactory = null)
{
    /// <summary>
    /// Makes the main host of a new docker.
    /// </summary>
    /// <param name="window">
    /// Tells in which window the host is. It is asked when a panel floats, and that window owns the new one.
    /// </param>
    /// <param name="show">Shows a content in the part of the window that the application has for docking.</param>
    /// <returns>The host.</returns>
    public AuraDockingHost CreateMainHost(Func<WindowId> window, Action<UIElement> show)
    {
        ArgumentNullException.ThrowIfNull(window);
        ArgumentNullException.ThrowIfNull(show);

        // A tab enters only the strips that have the same coordinator. So the tabs of this docker never mix with those of
        // documents, nor with those of another docker.
        var coordinator = new TabDragCoordinator(hosting, windowManager, spatialMapperFactory, dragVisuals, loggerFactory);
        var shared = new DockingHostGroup(window, windowFactory, windowManager, spatialMapperFactory, coordinator, loggerFactory);
        return new AuraDockingHost(shared, show);
    }
}
