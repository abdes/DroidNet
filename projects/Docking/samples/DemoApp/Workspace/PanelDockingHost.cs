// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using DroidNet.Docking.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Windows.System;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// A docking host in a panel, which needs no window. A floating dock is a box over the panel.
/// </summary>
internal sealed partial class PanelDockingHost : IDockingHost
{
    private const double BoxWidth = 260;
    private const double BoxHeight = 180;

    private readonly PanelDockingHost? main;
    private readonly Canvas layer;
    private readonly List<PanelTabs> tabs;
    private readonly ContentPresenter presenter = new();
    private readonly FrameworkElement view;
    private bool followsLine;

    /// <summary>
    /// Initializes a new instance of the <see cref="PanelDockingHost"/> class, which is a main host.
    /// </summary>
    public PanelDockingHost()
    {
        this.layer = new Canvas();
        this.tabs = [];

        // The presenter fills the panel, and the layer lies over it.
        var root = new Grid();
        root.Children.Add(this.presenter);
        root.Children.Add(this.layer);
        root.AddHandler(UIElement.KeyDownEvent, new KeyEventHandler(this.OnKeyDown), handledEventsToo: true);
        this.view = root;
    }

    private PanelDockingHost(PanelDockingHost main, Point position)
    {
        this.main = main;
        this.layer = main.layer;
        this.tabs = main.tabs;

        this.view = this.CreateBox();
        this.MoveTo(position);
        this.layer.Children.Add(this.view);
    }

    /// <inheritdoc/>
    public event EventHandler<DragEndedEventArgs>? DragEnded;

    /// <inheritdoc/>
    /// <remarks>A box has no button of its own. It goes with its last panel.</remarks>
    public event EventHandler? Closed
    {
        add { }
        remove { }
    }

    /// <inheritdoc/>
    public event EventHandler? PlacementChanged;

    /// <summary>
    /// Gets the element to put into the panel.
    /// </summary>
    public UIElement View => this.view;

    /// <inheritdoc/>
    public IDockingHost? Main => this.main;

    /// <inheritdoc/>
    public bool CanCreateHost => true;

    /// <inheritdoc/>
    /// <remarks>For a box it is its corner in the panel.</remarks>
    public string? Placement => this.main is null
        ? null
        : string.Create(CultureInfo.InvariantCulture, $"{Canvas.GetLeft(this.view)},{Canvas.GetTop(this.view)}");

    /// <inheritdoc/>
    public void Show(UIElement content)
    {
        this.presenter.Content = content;
        if (this.view is Grid box && content is DockPanel panel && this.main is not null && !this.followsLine)
        {
            // The border of the box continues the line of its dock, which changes in the same moment.
            this.followsLine = true;
            _ = panel.RegisterPropertyChangedCallback(DockPanel.IsInUseProperty, (_, _) => ContinueLine());
            panel.ActualThemeChanged += (_, _) => ContinueLine();
            ContinueLine();

            void ContinueLine() => box.DispatcherQueue.TryEnqueue(() => box.BorderBrush = panel.OutlineBrush);
        }
    }

    /// <inheritdoc/>
    public UIElement CreateTabs(IDock dock)
    {
        var dockTabs = new PanelTabs(dock, this);
        _ = this.tabs.RemoveAll(former => former.Dock.Docker is null);
        this.tabs.Add(dockTabs);
        return dockTabs.View;
    }

    /// <inheritdoc/>
    public Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true)
        => Task.FromResult<IDockingHost?>(new PanelDockingHost(this.main ?? this, ParsePlacement(placement)));

    /// <inheritdoc/>
    public Task MoveToAsync(string placement)
    {
        if (this.main is not null)
        {
            this.MoveTo(ParsePlacement(placement));
        }

        return Task.CompletedTask;
    }

    /// <inheritdoc/>
    public void Close()
    {
        this.presenter.Content = null;
        _ = this.layer.Children.Remove(this.view);
    }

    // Another host can have written it, and means nothing here.
    private static Point ParsePlacement(string? placement)
        => placement?.Split(',') is [var left, var top]
            && double.TryParse(left, NumberStyles.Float, CultureInfo.InvariantCulture, out var x)
            && double.TryParse(top, NumberStyles.Float, CultureInfo.InvariantCulture, out var y)
                ? new Point(x, y)
                : new Point(40, 40);

    private Grid CreateBox()
    {
        var box = new Grid
        {
            Width = BoxWidth,
            Height = BoxHeight,
            BorderThickness = new Thickness(1),
            BorderBrush = (Brush)Application.Current.Resources["DockOutlineBrush"],
            CornerRadius = new CornerRadius(8),
        };
        box.Children.Add(this.presenter);
        return box;
    }

    // A box stays where it can be reached.
    private void MoveTo(Point position)
    {
        Canvas.SetLeft(this.view, Math.Clamp(position.X, 0, Math.Max(0, this.layer.ActualWidth - 40)));
        Canvas.SetTop(this.view, Math.Clamp(position.Y, 0, Math.Max(0, this.layer.ActualHeight - 24)));
    }

    private void OnKeyDown(object sender, KeyRoutedEventArgs args)
    {
        if (args.Key == VirtualKey.Escape)
        {
            this.tabs.ForEach(dockTabs => dockTabs.CancelDrag());
        }
    }

    private void ReportMoved() => this.PlacementChanged?.Invoke(this, EventArgs.Empty);

    // What the tab was dropped on: other tabs, or nothing, and then it gets a box.
    private void EndDrag(IDockable panel, Point position)
    {
        var end = this.tabs.FindLast(dockTabs => dockTabs.Contains(position, this.layer)) is { } target
            ? new DragEnd(panel, target.Host, target.Dock, target.PositionAt(position, this.layer, panel))
            : new DragEnd(panel, new PanelDockingHost(this.main ?? this, position));

        this.DragEnded?.Invoke(this, new DragEndedEventArgs(end));
    }

    /// <summary>
    /// The tabs of a dock.
    /// </summary>
    private sealed class PanelTabs
    {
        private const double DragThreshold = 6;

        private readonly StackPanel strip = new() { Orientation = Orientation.Horizontal, Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent) };
        private readonly TextBlock ghost = new() { IsHitTestVisible = false };
        private IDockable? pressed;
        private Point start;
        private bool isDragging;
        private bool isMovingBox;

        public PanelTabs(IDock dock, PanelDockingHost host)
        {
            this.Dock = dock;
            this.Host = host;
            ((System.Collections.Specialized.INotifyCollectionChanged)dock.Dockables).CollectionChanged += (_, _) => this.Update();
            dock.PropertyChanged += (_, _) => this.Update();
            this.strip.PointerPressed += this.OnStripPressed;
            this.strip.PointerMoved += this.OnPointerMoved;
            this.strip.PointerReleased += this.OnPointerReleased;
            this.strip.PointerCaptureLost += (_, _) => this.CancelDrag();
            this.strip.LayoutUpdated += (_, _) => this.UpdateShownTabBounds();
            this.Update();
        }

        public IDock Dock { get; }

        public PanelDockingHost Host { get; }

        public UIElement View => this.strip;

        public bool Contains(Point position, UIElement layer) => this.strip.IsLoaded && BoundsOf(this.strip, layer).Contains(position);

        // The number of the other tabs whose middle is left of the mouse.
        public int PositionAt(Point position, UIElement layer, IDockable panel)
            => this.strip.Children.OfType<FrameworkElement>()
                .Where(tab => tab.Tag != panel)
                .Count(tab => BoundsOf(tab, layer) is var bounds && bounds.Left + (bounds.Width / 2) < position.X);

        public void CancelDrag()
        {
            this.pressed = null;
            this.isDragging = false;
            this.isMovingBox = false;
            _ = this.Host.layer.Children.Remove(this.ghost);
            foreach (var tab in this.strip.Children)
            {
                tab.Opacity = 1;
            }
        }

        private static Rect BoundsOf(FrameworkElement element, UIElement layer)
            => element.TransformToVisual(layer).TransformBounds(new Rect(0, 0, element.ActualWidth, element.ActualHeight));

        private void Update()
        {
            this.strip.Children.Clear();
            foreach (var panel in this.Dock.Dockables)
            {
                var tab = new Border
                {
                    Tag = panel,
                    Padding = new Thickness(11, 0, 11, 0),
                    Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent),
                    Child = new TextBlock { Text = panel.TabbedTitle, FontSize = 12, VerticalAlignment = VerticalAlignment.Center },
                };
                tab.PointerPressed += (_, args) => this.OnTabPressed(panel, args);
                this.strip.Children.Add(tab);
            }
        }

        // The line around the dock goes around the tab of the panel that shows.
        private void UpdateShownTabBounds()
        {
            var shown = this.strip.Children.OfType<FrameworkElement>().FirstOrDefault(tab => tab.Tag == this.Dock.ActiveDockable);
            var bounds = shown is null || this.strip.Children.Count < 2 ? default : BoundsOf(shown, this.strip);
            if (DockPanel.GetShownTabBounds(this.strip) != bounds)
            {
                DockPanel.SetShownTabBounds(this.strip, bounds);
            }
        }

        // Beside the tabs, the bar moves the box.
        private void OnStripPressed(object sender, PointerRoutedEventArgs args)
        {
            if (this.pressed is null && this.Host.Main is not null && this.strip.CapturePointer(args.Pointer))
            {
                this.isMovingBox = true;
                this.start = args.GetCurrentPoint(this.Host.view).Position;
            }
        }

        private void OnTabPressed(IDockable panel, PointerRoutedEventArgs args)
        {
            if (this.strip.CapturePointer(args.Pointer))
            {
                this.pressed = panel;
                this.start = args.GetCurrentPoint(this.Host.layer).Position;
            }
        }

        private void OnPointerMoved(object sender, PointerRoutedEventArgs args)
        {
            if (this.isMovingBox)
            {
                var corner = args.GetCurrentPoint(this.Host.layer).Position;
                this.Host.MoveTo(new Point(corner.X - this.start.X, corner.Y - this.start.Y));
                return;
            }

            if (this.pressed is null)
            {
                return;
            }

            var position = args.GetCurrentPoint(this.Host.layer).Position;
            if (!this.isDragging)
            {
                if (Math.Abs(position.X - this.start.X) < DragThreshold && Math.Abs(position.Y - this.start.Y) < DragThreshold)
                {
                    return;
                }

                this.isDragging = true;
                this.ghost.Text = this.pressed.TabbedTitle;
                this.Host.layer.Children.Add(this.ghost);
                this.strip.Children.OfType<FrameworkElement>().First(tab => tab.Tag == this.pressed).Opacity = 0.3;
            }

            Canvas.SetLeft(this.ghost, position.X + 8);
            Canvas.SetTop(this.ghost, position.Y + 8);
        }

        private void OnPointerReleased(object sender, PointerRoutedEventArgs args)
        {
            var panel = this.pressed;
            var wasDragging = this.isDragging;
            var hasMovedBox = this.isMovingBox;
            var position = args.GetCurrentPoint(this.Host.layer).Position;

            this.CancelDrag();
            this.strip.ReleasePointerCapture(args.Pointer);
            if (hasMovedBox)
            {
                this.Host.ReportMoved();
            }

            if (panel is null)
            {
                return;
            }

            if (wasDragging)
            {
                this.Host.EndDrag(panel, position);
            }
            else
            {
                _ = this.Dock.Docker?.ShowAsync(panel);
            }
        }
    }
}
