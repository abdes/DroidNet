// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Specialized;
using System.ComponentModel;
using System.Diagnostics.CodeAnalysis;
using DroidNet.Aura.Controls;
using DroidNet.Coordinates;
using DroidNet.Docking;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Foundation;
using Windows.Graphics.Imaging;
using DockPanel = DroidNet.Docking.Controls.DockPanel;

namespace DroidNet.Aura.Docking;

/// <summary>
/// Connects the tabs of Aura to a dock. The strip shows the panels of the dock, and what a person does with a tab goes to the
/// docker.
/// </summary>
[SuppressMessage("Design", "CA1001:Types that own disposable fields should be disposable", Justification = "The picture belongs to whatever shows it, and one that nobody asked for has no other owner than the garbage collector")]
internal sealed partial class DockTabs
{
    private const int PictureWidth = 300;

    // A dock at an edge can be as wide or as high as the main window. A window of its own has the shape of a panel.
    private const double MinimumLength = 240;
    private const double MaximumLength = 640;

    // What always remains of the title bar to move a window, however many tabs it has.
    private const double MinimumGrip = 32;

    private readonly AuraDockingHost host;
    private readonly IDock dock;
    private readonly DockingHostGroup group;
    private readonly Func<IDockable, IconSource?>? iconOf;
    private readonly ILogger logger;
    private readonly TabStrip strip;

    private int synchronizations;
    private bool isTearingOut;
    private IDockable? picturedPanel;
    private SoftwareBitmap? picture;
    private DockPanel? dockPanel;
    private (double Tabs, double Buttons, double Least, double Scale) titleBarUse;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockTabs"/> class.
    /// </summary>
    /// <param name="host">The host that shows the dock.</param>
    /// <param name="dock">The dock.</param>
    /// <param name="group">What the hosts of one docker share.</param>
    /// <param name="iconOf">Makes the icon of a panel, if there are icons.</param>
    public DockTabs(AuraDockingHost host, IDock dock, DockingHostGroup group, Func<IDockable, IconSource?>? iconOf)
    {
        this.host = host;
        this.dock = dock;
        this.group = group;
        this.iconOf = iconOf;
        this.logger = group.LoggerFactory?.CreateLogger<DockTabs>() ?? NullLogger<DockTabs>.Instance;

        // The dock draws the shape of the selected tab, and has the button that closes its panel.
        this.strip = new TabStrip
        {
            LoggerFactory = group.LoggerFactory,
            TabWidthPolicy = TabWidthPolicy.Compact,
            TabOverflow = TabOverflow.List,
            TabSize = TabSize.Small,
            TabLook = TabLook.Plain,
            ShowsTabButtons = false,
            IsInUse = false,
        };
        _ = this.strip.RegisterPropertyChangedCallback(
            TabStrip.SelectedTabBoundsProperty,
            (_, _) => this.TellShownTab());
        this.strip.Loaded += this.OnLoaded;
        this.strip.SelectionChanged += this.OnSelectionChanged;
        if (host.Main is not null)
        {
            this.strip.Margin = new Thickness(0, 0, MinimumGrip, 0);
            this.strip.LayoutUpdated += (_, _) => this.UpdateTitleBar();
        }

        this.strip.TabCloseRequested += this.OnTabCloseRequested;
        this.strip.TabDetachRequested += this.OnTabDetachRequested;
        this.strip.TabTearOutRequested += this.OnTabTearOutRequested;
        this.strip.TabDragComplete += this.OnTabDragComplete;
        this.strip.TabDragImageRequest += this.OnTabDragImageRequest;
        this.strip.AddHandler(UIElement.PointerPressedEvent, new PointerEventHandler((_, _) => this.TakePicture()), handledEventsToo: true);

        ((INotifyCollectionChanged)dock.Dockables).CollectionChanged += (_, _) =>
        {
            this.Synchronize();
            this.TellShownTab();
        };
        dock.PropertyChanged += this.OnDockPropertyChanged;
        this.Synchronize();
    }

    /// <summary>
    /// Gets the control.
    /// </summary>
    public UIElement View => this.strip;

    /// <summary>
    /// Makes the strip show what the dock says.
    /// </summary>
    public void Synchronize()
    {
        if (this.group.IsDragging)
        {
            // The strips have their own order while a tab is dragged, and are synchronized when that ends.
            return;
        }

        this.synchronizations++;
        this.SynchronizeItems();

        // The strip selects an item that was added, but later. What it selects then was not chosen by a person.
        if (!this.strip.DispatcherQueue.TryEnqueue(EndSynchronization))
        {
            EndSynchronization();
        }

        void EndSynchronization()
        {
            if (!this.group.IsDragging)
            {
                this.SynchronizeItems();
            }

            this.synchronizations--;
        }
    }

    private static IDockable? PanelOf(TabItem? item) => item?.CommandParameter as IDockable;

    private void SynchronizeItems()
    {
        var panels = this.dock.Dockables;
        var items = this.strip.Items;

        // Tabs of panels that left, and a second one of a panel whose tab was dropped here.
        for (var index = items.Count - 1; index >= 0; index--)
        {
            var panel = PanelOf(items[index]);
            if (panel is null || !panels.Contains(panel) || items.Take(index).Any(item => PanelOf(item) == panel))
            {
                items.RemoveAt(index);
            }
        }

        for (var index = 0; index < panels.Count; index++)
        {
            var panel = panels[index];
            var current = items.ToList().FindIndex(item => PanelOf(item) == panel);
            if (current == -1)
            {
                items.Insert(index, this.CreateItem(panel));
            }
            else
            {
                items[current].Header = panel.TabbedTitle;
                if (current != index)
                {
                    items.Move(current, index);
                }
            }
        }

        this.strip.SelectedItem = items.FirstOrDefault(item => PanelOf(item) == this.dock.ActiveDockable);
    }

    // Aura does not let a tab out of its strip that cannot be closed. Pinning means nothing for a panel.
    private TabItem CreateItem(IDockable panel) => new()
    {
        Header = panel.TabbedTitle,
        Icon = this.iconOf?.Invoke(panel),
        CommandParameter = panel,
        IsClosable = true,
        IsPinLocked = true,
    };

    private void OnDockPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(IDock.ActiveDockable) or null or "")
        {
            this.Synchronize();
        }
    }

    private void OnLoaded(object sender, RoutedEventArgs args)
    {
        // Tabs are dragged only in a window that Aura knows.
        var window = this.strip.XamlRoot.ContentIslandEnvironment.AppWindowId;
        this.strip.WindowId = window;
        this.strip.DragCoordinator = this.group.Windows.GetWindow(window) is null ? null : this.group.Coordinator;

        if (this.dockPanel is null && this.FindDockPanel() is { } found)
        {
            this.dockPanel = found;
            _ = found.RegisterPropertyChangedCallback(DockPanel.IsInUseProperty, (_, _) => this.ShowUse(found));

            // Another theme has another line, which the border of a window has to be told.
            found.ActualThemeChanged += (_, _) => this.ShowUse(found);
            this.ShowUse(found);
        }
    }

    // One name is a title. While tabs are dragged, the strip has them before the dock, or no longer.
    private void TellShownTab()
        => DockPanel.SetShownTabBounds(
            this.strip,
            this.strip.Items.Count > 1 || this.dock.Dockables.Count > 1 ? this.strip.SelectedTabBounds : default);

    // The dock changes its line in the same moment, before or after this is told, so the line is asked for later.
    private void ShowUse(DockPanel panel)
    {
        this.strip.IsInUse = panel.IsInUse;
        _ = this.strip.DispatcherQueue.TryEnqueue(() => this.host.ContinueLine(panel.OutlineBrush));
    }

    // Behind the tabs begins the part that moves the window. A tab under that part would be dead.
    private void UpdateTitleBar()
    {
        if (this.dockPanel is null || !this.strip.IsLoaded)
        {
            return;
        }

        // The window measures in pixels of its display, so another scale is another width.
        var least = DockPanel.Gap + this.strip.LeastWidth + MinimumGrip + this.dockPanel.ButtonsWidth + (DockPanel.Gap / 2);
        var use = (Tabs: this.strip.UsedWidth, Buttons: this.dockPanel.ButtonsWidth, Least: least, Scale: this.strip.XamlRoot.RasterizationScale);
        if (use != this.titleBarUse)
        {
            this.titleBarUse = use;
            this.host.SetTitleBarUse(use.Tabs, use.Buttons);
            this.host.SetLeastWidth(use.Least);
        }
    }

    private void OnSelectionChanged(object? sender, TabSelectionChangedEventArgs args)
    {
        if (this.synchronizations == 0
            && !this.group.IsDragging
            && PanelOf(args.NewItem) is { IsActive: false } panel
            && panel.Owner == this.dock)
        {
            _ = this.dock.Docker?.ShowAsync(panel);
            this.TakePicture();
        }
    }

    private void OnTabCloseRequested(object? sender, TabCloseRequestedEventArgs args)
    {
        if (PanelOf(args.Item) is { } panel && panel.Owner == this.dock)
        {
            this.dock.Docker?.Close(panel);
        }
    }

    // The tab leaves this strip, which may be its own or one that it only passes. Nothing changes for the dock.
    private void OnTabDetachRequested(object? sender, TabDetachRequestedEventArgs args)
    {
        this.group.IsDragging = true;
        var panel = PanelOf(args.Item);
        for (var index = this.strip.Items.Count - 1; index >= 0; index--)
        {
            if (PanelOf(this.strip.Items[index]) == panel)
            {
                this.strip.Items.RemoveAt(index);
            }
        }
    }

    // The tab was dropped where no strip is. This one is where the drag began.
    private void OnTabTearOutRequested(object? sender, TabTearOutRequestedEventArgs args)
    {
        if (PanelOf(args.Item) is not { } panel)
        {
            return;
        }

        this.isTearingOut = true;
        var window = this.group.Windows.GetWindow(this.strip.WindowId)?.Window;
        var position = this.group.SpatialMapperFactory(window, this.strip).ToPhysicalScreen(args.ScreenDropPoint.AsScreen());
        this.AfterDrag(() => this.FloatAsync(panel, position));
    }

    private void OnTabDragComplete(object? sender, TabDragCompleteEventArgs args)
    {
        if (this.isTearingOut)
        {
            // The strip tells this too, after it told that the tab was torn out.
            this.isTearingOut = false;
            return;
        }

        var panel = PanelOf(args.Item);
        var isDroppedHere = panel is not null && ReferenceEquals(args.DestinationStrip, this.strip);
        this.AfterDrag(() =>
        {
            if (isDroppedHere)
            {
                this.host.ReportDragEnd(new DragEnd(panel!, this.host, this.dock, args.NewIndex ?? -1));

                // The mouse is in this window now, and so is what people do next.
                this.group.Windows.GetWindow(this.strip.WindowId)?.Window.Activate();
            }

            return Task.CompletedTask;
        });
    }

    private async Task FloatAsync(IDockable panel, SpatialPoint<PhysicalScreenSpace> position)
    {
        var view = this.FindDockPanel();
        var size = new Size(
            Math.Clamp(view?.ActualWidth ?? 0, MinimumLength, MaximumLength),
            Math.Clamp(view?.ActualHeight ?? 0, MinimumLength, MaximumLength));
        if (await this.host.CreateHostAtAsync(position, size).ConfigureAwait(true) is { } created)
        {
            this.host.ReportDragEnd(new DragEnd(panel, created));
        }
    }

    // The coordinator still uses the strips while it tells how the drag ended. The arrangement changes when it is done.
    private void AfterDrag(Func<Task> action) => _ = this.strip.DispatcherQueue.TryEnqueue(() => this.EndDrag(action));

    private async void EndDrag(Func<Task> action)
    {
        try
        {
            await action().ConfigureAwait(true);
        }
        finally
        {
            this.group.EndDrag();
        }
    }

    private DockPanel? FindDockPanel()
    {
        DependencyObject? element = this.strip;
        while (element is not null and not DockPanel)
        {
            element = VisualTreeHelper.GetParent(element);
        }

        return element as DockPanel;
    }

    // The picture of the panel must be there when the drag asks for it, and to take one needs time.
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A drag without a picture is as good")]
    private async void TakePicture()
    {
        if (this.dock.ActiveDockable is not { } panel || this.FindDockPanel() is not { } view)
        {
            return;
        }

        try
        {
            var target = new RenderTargetBitmap();
            await target.RenderAsync(view, PictureWidth, 0);
            var pixels = await target.GetPixelsAsync();
            if (this.dock.ActiveDockable == panel)
            {
                this.picture?.Dispose();
                this.picture = SoftwareBitmap.CreateCopyFromBuffer(
                    pixels,
                    BitmapPixelFormat.Bgra8,
                    target.PixelWidth,
                    target.PixelHeight,
                    BitmapAlphaMode.Premultiplied);
                this.picturedPanel = panel;
            }
        }
        catch (Exception exception)
        {
            this.LogPictureFailed(exception);
        }
    }

    private void OnTabDragImageRequest(object? sender, TabDragImageRequestEventArgs args)
    {
        if (this.picture is null || this.picturedPanel != PanelOf(args.Item))
        {
            return;
        }

        // What shows it disposes it.
        args.PreviewBitmap = this.picture;
        this.picture = null;
    }
}
