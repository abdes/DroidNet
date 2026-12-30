// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Detail;
using DroidNet.Docking.Workspace;
using DroidNet.Mvvm;
using Microsoft.UI.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Windows.System;
using Windows.UI.Core;

namespace DroidNet.Docking.Layouts.GridFlow;

/// <summary>
/// Represents a layout engine that arranges dockable entities in a grid flow layout.
/// </summary>
/// <param name="dockViewFactory">The factory used to create views for docks.</param>
/// <remarks>
/// The <see cref="GridFlowLayout"/> class provides methods to start and end layouts, place docks and trays, and manage layout flows
/// in a grid-based layout. It uses a resizable vector grid to arrange the dockable entities.
/// </remarks>
public sealed class GridFlowLayout(IDockViewFactory dockViewFactory) : LayoutEngine
{
    private const int MinDockPanelLength = 90;
    private const int MinTrayLength = 26;

    private readonly Dictionary<DockId, CachedView> cachedViews = [];

    // The views of the panels. They are kept here, so that a panel has the same one in every dock and every host.
    private readonly HostedViews panelViews = new();
    private GridFlow? root;

    /// <summary>
    /// Gets the current resizable vector grid.
    /// </summary>
    public ResizableVectorGrid CurrentGrid => ((GridFlow)this.CurrentFlow).Grid;

    /// <inheritdoc/>
    /// <remarks>The views of the docks that left their docker since the previous layout are forgotten.</remarks>
    public override LayoutFlow StartLayout(ILayoutSegment segment)
    {
        foreach (var closed in this.cachedViews.Where(entry => entry.Value.Dock.Docker is null).Select(entry => entry.Key).ToList())
        {
            _ = this.cachedViews.Remove(closed);
        }

        this.root = new GridFlow(segment)
        {
            Description = $"Root Grid {segment}",
            Grid = new ResizableVectorGrid(ToGridOrientation(segment.Orientation)) { Name = "Workspace Root", Padding = new Thickness(DockPanel.Gap) },
        };
        AddPutBackKey(this.root.Grid, segment.Docker);
        return this.root;
    }

    /// <inheritdoc/>
    public override void PlaceDock(IDock dock)
    {
        var length = this.CurrentFlow.IsHorizontal ? dock.Width.ToGridLength() : dock.Height.ToGridLength();
        this.CurrentGrid.AddResizableItem(this.GetViewForDock(dock, this.CurrentGrid), length, MinDockPanelLength);
    }

    /// <inheritdoc/>
    public override void PlaceTray(TrayGroup tray)
    {
        Debug.Assert(tray.Docks.Count != 0, "don't place a tray if it is empty");

        var trayControl = new DockTray { ViewModel = new DockTrayViewModel(tray) };
        this.CurrentGrid.AddFixedSizeItem(trayControl, GridLength.Auto, MinTrayLength);
    }

    /// <inheritdoc/>
    public override void PlaceFloatingDock(IDock dock, IDockingHost host)
        => host.Show(this.GetViewForDock(dock, grid: null));

    /// <inheritdoc/>
    public override LayoutFlow StartFlow(ILayoutSegment segment)
    {
        var newVector = new ResizableVectorGrid(ToGridOrientation(segment.Orientation)) { Name = segment.ToString() };

        var length = segment.StretchToFill
            ? new GridLength(1, GridUnitType.Star)
            : GetGridLengthForSegment(segment, newVector.VectorOrientation);

        this.CurrentGrid.AddResizableItem(newVector, length, MinDockPanelLength);

        return new GridFlow(segment)
        {
            Description = $"Grid for {segment}",
            Grid = newVector,
        };
    }

    /// <inheritdoc/>
    public override void EndFlow() => this.CurrentGrid.AdjustSizes();

    /// <inheritdoc/>
    public override void EndLayout()
    {
        Debug.Assert(this.root is not null, "a layout can only end after it was started");
        var docker = this.root.Segment.Docker;
        docker.Host.Show(this.root.Grid);
        this.panelViews.RetainOnly(docker.Dockables.Select(panel => panel.ViewModel));
    }

    private static Orientation ToGridOrientation(DockGroupOrientation orientation)
        => orientation == DockGroupOrientation.Vertical ? Orientation.Vertical : Orientation.Horizontal;

    // It works from the main host, whatever is in use there, because the reason to press it is a window that cannot be reached.
    private static void AddPutBackKey(UIElement root, IDocker docker)
    {
        var accelerator = new KeyboardAccelerator { Key = VirtualKey.Enter, Modifiers = VirtualKeyModifiers.Menu | VirtualKeyModifiers.Shift };
        accelerator.Invoked += (_, args) =>
        {
            args.Handled = docker.Dockables.Any(panel => panel.Owner?.State == DockingState.Floating);
            docker.PinFloatingDocks();
        };
        root.KeyboardAcceleratorPlacementMode = KeyboardAcceleratorPlacementMode.Hidden;
        root.KeyboardAccelerators.Add(accelerator);
    }

    // A press or a key is what tells where people work, also when something in the dock has handled it. The keyboard focus does
    // not: WinUI moves it on its own when a view leaves its place. The Tab key goes down in one dock and up in the next. A key
    // that is held for a shortcut says nothing: the shortcut is for the dock in use.
    private static void ReportUse(UIElement view, IDock dock)
    {
        view.AddHandler(UIElement.PointerPressedEvent, new PointerEventHandler((_, _) => dock.Docker?.Use(dock)), handledEventsToo: true);
        view.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler((_, args) => UseUnlessShortcut(args.Key)), handledEventsToo: true);
        view.AddHandler(
            UIElement.KeyUpEvent,
            new KeyEventHandler((_, args) =>
            {
                if (args.Key == VirtualKey.Tab)
                {
                    dock.Docker?.Use(dock);
                }
            }),
            handledEventsToo: true);

        void UseUnlessShortcut(VirtualKey key)
        {
            var isShortcut = key is VirtualKey.Control or VirtualKey.Shift or VirtualKey.Menu or VirtualKey.Escape
                || IsDown(VirtualKey.Control)
                || IsDown(VirtualKey.Menu);
            if (!isShortcut)
            {
                dock.Docker?.Use(dock);
            }
        }

        static bool IsDown(VirtualKey key) => InputKeyboardSource.GetKeyStateForCurrentThread(key).HasFlag(CoreVirtualKeyStates.Down);
    }

    private static GridLength GetGridLengthForSegment(ILayoutSegment segment, Orientation gridOrientation)
    {
        // The docker measured the segment before the layout started.
        var measured = (LayoutSegment)segment;
        Length? length = gridOrientation == Orientation.Vertical ? measured.MeasuredWidth : measured.MeasuredHeight;
        return length is { IsNullOrEmpty: false } ? length.ToGridLength() : GridLength.Auto;
    }

    private UIElement GetViewForDock(IDock dock, ResizableVectorGrid? grid)
    {
        if (this.cachedViews.TryGetValue(dock.Id, out var cachedView))
        {
            var removed = cachedView.ParentGrid?.Children.Remove(cachedView.View) != false;
            Debug.Assert(removed, $"failed to remove cached view from owner grid for dock {dock}");

            cachedView.ParentGrid = grid;
            return cachedView.View;
        }

        var newView = dockViewFactory.CreateViewForDock(dock);
        if (newView is DockPanel dockPanel)
        {
            dockPanel.ShareViews(this.panelViews);
        }

        ReportUse(newView, dock);

        this.cachedViews.Add(
            dock.Id,
            new CachedView()
            {
                Dock = dock,
                ParentGrid = grid,
                View = newView,
            });
        return newView;
    }

    private sealed class GridFlow(ILayoutSegment segment) : LayoutFlow(segment)
    {
        public ILayoutSegment Segment { get; } = segment;

        public required ResizableVectorGrid Grid { get; init; }
    }

    private sealed class CachedView
    {
        public required IDock Dock { get; init; }

        public ResizableVectorGrid? ParentGrid { get; set; }

        public required UIElement View { get; init; }
    }
}
