// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Drag;
using DroidNet.Aura.Windowing;
using DroidNet.Coordinates;
using Microsoft.Extensions.Logging;
using Microsoft.UI;

namespace DroidNet.Aura.Docking;

/// <summary>
/// What the hosts of one docker share.
/// </summary>
/// <param name="mainWindow">Tells the window that owns those of the floating docks.</param>
/// <param name="windowFactory">Makes windows.</param>
/// <param name="windows">The window manager.</param>
/// <param name="spatialMapperFactory">Converts between coordinates.</param>
/// <param name="coordinator">The coordinator that all tabs of the docker have, and no others.</param>
/// <param name="loggerFactory">The logger factory, if there is one.</param>
internal sealed class DockingHostGroup(
    Func<WindowId> mainWindow,
    IWindowFactory windowFactory,
    IWindowManagerService windows,
    SpatialMapperFactory spatialMapperFactory,
    ITabDragCoordinator coordinator,
    ILoggerFactory? loggerFactory)
{
    // The tabs live as long as their docks.
    private readonly List<WeakReference<DockTabs>> tabs = [];

    /// <summary>
    /// Gets the window that owns those of the floating docks.
    /// </summary>
    public WindowId MainWindow => mainWindow();

    /// <summary>
    /// Gets what makes windows.
    /// </summary>
    public IWindowFactory WindowFactory => windowFactory;

    /// <summary>
    /// Gets the window manager.
    /// </summary>
    public IWindowManagerService Windows => windows;

    /// <summary>
    /// Gets what converts between coordinates.
    /// </summary>
    public SpatialMapperFactory SpatialMapperFactory => spatialMapperFactory;

    /// <summary>
    /// Gets the coordinator that all tabs of the docker have, and no others.
    /// </summary>
    public ITabDragCoordinator Coordinator => coordinator;

    /// <summary>
    /// Gets the logger factory, if there is one.
    /// </summary>
    public ILoggerFactory? LoggerFactory => loggerFactory;

    /// <summary>
    /// Gets or sets a value indicating whether a tab has left its strip and is not dropped yet. Meanwhile the strips show
    /// something else than their docks, and what they report means nothing.
    /// </summary>
    public bool IsDragging { get; set; }

    /// <summary>
    /// Makes tabs known.
    /// </summary>
    /// <param name="dockTabs">The tabs of a dock.</param>
    public void Add(DockTabs dockTabs)
    {
        _ = this.tabs.RemoveAll(reference => !reference.TryGetTarget(out _));
        this.tabs.Add(new WeakReference<DockTabs>(dockTabs));
    }

    /// <summary>
    /// Ends a drag: every strip shows again what its dock says.
    /// </summary>
    public void EndDrag()
    {
        this.IsDragging = false;
        foreach (var reference in this.tabs.ToList())
        {
            if (reference.TryGetTarget(out var dockTabs))
            {
                dockTabs.Synchronize();
            }
        }
    }
}
