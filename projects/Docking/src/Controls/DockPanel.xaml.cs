// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Specialized;
using System.ComponentModel;
using DroidNet.Controls;
using DroidNet.Docking.Workspace;
using DroidNet.Mvvm;
using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Windows.System;
using DispatcherQueueTimer = Microsoft.UI.Dispatching.DispatcherQueueTimer;

namespace DroidNet.Docking.Controls;

/// <summary>A decorated panel that represents a dock.</summary>
[ViewModel(typeof(DockPanelViewModel))]
public sealed partial class DockPanel
{
    /// <summary>
    /// The height of the title bar, which has the tabs and the buttons.
    /// </summary>
    public const double TitleBarHeight = 26;

    /// <summary>
    /// The room between two docks, and between the tabs of a floating dock and the border of its window.
    /// </summary>
    public const double Gap = Docker.Gap;

    /// <summary>
    /// The height of the title bar in a window of its own, where there is room around the tabs.
    /// </summary>
    public const double WindowTitleBarHeight = TitleBarHeight + Gap;

    /// <summary>
    /// Identifies the <see cref="VmToViewConverter"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty VmToViewConverterProperty =
        DependencyProperty.Register(
            nameof(VmToViewConverter),
            typeof(IValueConverter),
            typeof(DockPanel),
            new PropertyMetadata(defaultValue: null, OnVmToViewConverterChanged));

    /// <summary>
    /// Identifies the <see cref="IsInUse"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty IsInUseProperty =
        DependencyProperty.Register(
            nameof(IsInUse),
            typeof(bool),
            typeof(DockPanel),
            new PropertyMetadata(defaultValue: false, OnIsInUseChanged));

    /// <summary>
    /// Identifies the <c>ShownTabBounds</c> attached property.
    /// </summary>
    public static readonly DependencyProperty ShownTabBoundsProperty =
        DependencyProperty.RegisterAttached(
            "ShownTabBounds",
            typeof(Rect),
            typeof(DockPanel),
            new PropertyMetadata(default(Rect)));

    private const string VmToViewConverterResourceKey = "VmToViewConverter";

    // A dock that has not changed its size for so long has its size.
    private static readonly TimeSpan RestTime = TimeSpan.FromMilliseconds(50);

    // The keys that work while panels are moved.
    private static readonly VirtualKey[] ManeuverKeys =
    [
        VirtualKey.Left, VirtualKey.Right, VirtualKey.Up, VirtualKey.Down,
        VirtualKey.H, VirtualKey.J, VirtualKey.K, VirtualKey.L, VirtualKey.O,
        VirtualKey.F, VirtualKey.T, VirtualKey.Escape,
    ];

    // The keys that work in the dock that is in use. The document has none of them, so its tabs can have the same.
    private static readonly (VirtualKey Key, VirtualKeyModifiers Modifiers)[] Shortcuts =
    [
        (VirtualKey.PageDown, VirtualKeyModifiers.Control),
        (VirtualKey.PageUp, VirtualKeyModifiers.Control),
        (VirtualKey.Enter, VirtualKeyModifiers.Menu),
        (VirtualKey.Enter, VirtualKeyModifiers.Menu | VirtualKeyModifiers.Shift),
        (VirtualKey.Escape, VirtualKeyModifiers.Shift),
    ];

    private readonly HostedViews ownViews = new();
    private readonly DispatcherQueueTimer rest;
    private HostedViews? sharedViews;
    private bool isPointerOver;
    private XamlRoot? observedRoot;
    private long shownTabToken;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockPanel"/> class.
    /// </summary>
    public DockPanel()
    {
        this.InitializeComponent();

        this.rest = this.DispatcherQueue.CreateTimer();
        this.rest.Interval = RestTime;
        this.rest.IsRepeating = false;
        this.SizeChanged += (_, _) =>
        {
            if (this.IsLoaded)
            {
                // It starts anew with each step.
                this.rest.Start();
            }
        };

        this.ViewModelChanged += (_, args) => this.OnViewModelChanged(args.OldValue);
        this.WhileLoaded(this.OnEntered, this.OnLeft);

        this.PointerEntered += (_, _) =>
        {
            this.ViewModel?.Aim();
            this.SetPointerOver(isOver: true);
        };
        this.PointerExited += (_, _) => this.SetPointerOver(isOver: false);

        this.ActualThemeChanged += (_, _) => this.UpdateLook();
        this.PanelRoot.SizeChanged += (_, _) => this.DrawOutline();
        this.PanelRoot.KeyboardAcceleratorPlacementMode = KeyboardAcceleratorPlacementMode.Hidden;
    }

    /// <summary>
    /// Gets or sets the converter that makes the view of a dockable's view model.
    /// </summary>
    /// <remarks>
    /// Setting this property on a DockPanel is particularly important when the docking workspace uses
    /// a child IoC container, in which the view models and views are registered. The global converter
    /// in this situation will not be able to resolve view models to views correctly.
    /// <para>
    /// When it is <see langword="null"/>, the panel uses the Application resource with the key
    /// "VmToViewConverter". The panel converts each dockable's view model once and keeps that view
    /// while the dockable stays in its dock, so a view already made is kept when the converter changes.
    /// </para>
    /// </remarks>
    public IValueConverter VmToViewConverter
    {
        get => (IValueConverter)this.GetValue(VmToViewConverterProperty);
        set => this.SetValue(VmToViewConverterProperty, value);
    }

    /// <summary>
    /// Gets a value indicating whether this is the dock that people work in, as its docker says.
    /// </summary>
    public bool IsInUse
    {
        get => (bool)this.GetValue(IsInUseProperty);
        private set => this.SetValue(IsInUseProperty, value);
    }

    /// <summary>
    /// Gets the width that the buttons take at the right end of the title bar.
    /// </summary>
    public double ButtonsWidth => this.Buttons.ActualWidth;

    /// <summary>
    /// Gets the brush of the line around the dock. A window that has only this dock gives its border the same.
    /// </summary>
    public Brush OutlineBrush => this.Outline.Stroke;

    /// <summary>
    /// Gets where the tab of the panel that shows is.
    /// </summary>
    /// <param name="tabs">The tabs that a host made for a dock.</param>
    /// <returns>The place of the tab in the tabs. It is empty when no tab is seen, or when there is only a title.</returns>
    public static Rect GetShownTabBounds(DependencyObject tabs)
    {
        ArgumentNullException.ThrowIfNull(tabs);
        return (Rect)tabs.GetValue(ShownTabBoundsProperty);
    }

    /// <summary>
    /// Tells where the tab of the panel that shows is. The host that made the tabs keeps it true. The line around the dock goes
    /// around that tab, so the tabs themselves need not mark it. A dock with one panel shows a title and no tab, so nothing is
    /// told then.
    /// </summary>
    /// <param name="tabs">The tabs that a host made for a dock.</param>
    /// <param name="value">The place of the tab in the tabs.</param>
    public static void SetShownTabBounds(DependencyObject tabs, Rect value)
    {
        ArgumentNullException.ThrowIfNull(tabs);
        tabs.SetValue(ShownTabBoundsProperty, value);
    }

    /// <inheritdoc/>
    public override string ToString() => $"{nameof(DockPanel)} [{this.ViewModel?.Title ?? string.Empty}]";

    /// <summary>
    /// Shows the views that the panels of all docks share, so that a panel keeps its view when it goes to another dock. The
    /// layout engine keeps and releases them. Alone, a dock panel has its own.
    /// </summary>
    /// <param name="views">The views.</param>
    internal void ShareViews(HostedViews views)
    {
        this.sharedViews = views;
        this.ShowActiveDockable();
    }

    // A panel can have docks of its own inside. When people work in one of them, the keys are for that one.
    private static bool HasDockInUse(DependencyObject element)
    {
        for (var index = 0; index < VisualTreeHelper.GetChildrenCount(element); index++)
        {
            var child = VisualTreeHelper.GetChild(element, index);
            if (child is DockPanel { IsInUse: true } || HasDockInUse(child))
            {
                return true;
            }
        }

        return false;
    }

    private static void OnIsInUseChanged(DependencyObject d, DependencyPropertyChangedEventArgs args)
        => ((DockPanel)d).UpdateLook();

    private static void OnVmToViewConverterChanged(DependencyObject d, DependencyPropertyChangedEventArgs args)
        => ((DockPanel)d).ShowActiveDockable();

    /// <summary>
    /// Shows the view of the active dockable: the one this panel already made for its view model, or a new one from
    /// the converter. A dockable that already left the dock shows nothing.
    /// </summary>
    private void ShowActiveDockable()
    {
        if (this.sharedViews is null && !this.IsLoaded)
        {
            // A view must not be made before it is known who keeps it.
            return;
        }

        var active = this.ViewModel?.ActiveDockable;
        var viewModel = active is not null && this.ViewModel!.Dockables.Contains(active) ? active.ViewModel : null;
        this.ActiveDockableContent.Content = viewModel is null
            ? null
            : (this.sharedViews ?? this.ownViews).GetOrCreate(viewModel, this.VmToViewConverter ?? DefaultVmToViewConverter());

        static IValueConverter? DefaultVmToViewConverter()
            => Application.Current.Resources.TryGetValue(VmToViewConverterResourceKey, out var converter)
                ? converter as IValueConverter
                : null;
    }

    /// <summary>
    /// Releases the views of dockables that are no longer in the dock, such as a closed dockable or one moved to
    /// another dock, which makes its own view there.
    /// </summary>
    private void ReleaseDepartedViews()
        => this.ownViews.RetainOnly(this.ViewModel?.Dockables.Select(dockable => dockable.ViewModel) ?? []);

    private void OnViewModelChanged(DockPanelViewModel? former)
    {
        if (former is not null)
        {
            former.PropertyChanged -= this.OnViewModelPropertyChanged;
            ((INotifyCollectionChanged)former.Dockables).CollectionChanged -= this.OnDockablesChanged;
            former.IsActive = false;
        }

        if (this.ViewModel is { } viewModel)
        {
            viewModel.PropertyChanged += this.OnViewModelPropertyChanged;
            ((INotifyCollectionChanged)viewModel.Dockables).CollectionChanged += this.OnDockablesChanged;
            viewModel.IsActive = true;
            this.MoveButton.Command = new ShiftCommand(viewModel.ToggleDockingModeCommand, viewModel.ToggleMovingAllCommand);
            this.CloseButton.Command = new ShiftCommand(viewModel.CloseCommand, viewModel.CloseAllCommand);
            this.ArrangeTitleBar();
            this.ShowTabs(viewModel.CreateTabs());
            this.IsInUse = viewModel.IsInUse;
            this.UpdateKeys();
            this.UpdateLook();
        }

        this.ShowActiveDockable();
        this.ReleaseDepartedViews();
        if (this.IsLoaded)
        {
            this.TellSize();
        }
    }

    private void OnDockablesChanged(object? sender, NotifyCollectionChangedEventArgs args)
    {
        // The active dockable may be the one that left: replace it on screen before its view is released.
        this.ShowActiveDockable();
        this.ReleaseDepartedViews();
        this.ArrangeTitleBar();
        this.DrawOutline();
    }

    private void OnEntered()
    {
        _ = this.ViewModel?.IsActive = true;

        // WinUI holds what a timer calls, so a panel that is gone would never be released.
        this.rest.Tick += this.OnRest;
        this.ShowActiveDockable();

        // Nobody tells that the mouse left a dock that was taken from under it.
        this.SetPointerOver(isOver: false);
        this.ObserveScale(this.XamlRoot);
        this.TellSize();
    }

    private void OnLeft()
    {
        _ = this.ViewModel?.IsActive = false;
        this.rest.Stop();
        this.rest.Tick -= this.OnRest;
        this.ObserveScale(root: null);
    }

    private void OnRest(DispatcherQueueTimer sender, object args) => this.TellSize();

    private void OnViewModelPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (this.ViewModel is not { } viewModel)
        {
            return;
        }

        switch (args.PropertyName)
        {
            case nameof(DockPanelViewModel.ActiveDockable):
                this.ShowActiveDockable();
                break;

            case nameof(DockPanelViewModel.IsInUse):
                this.IsInUse = viewModel.IsInUse;
                this.UpdateKeys();
                break;

            case nameof(DockPanelViewModel.TakesKeys):
                this.UpdateKeys();
                break;

            case nameof(DockPanelViewModel.IsInDockingMode):
                if (viewModel.IsInDockingMode)
                {
                    viewModel.OfferTarget(this.GetBounds);
                }

                this.UpdateLook();
                break;

            case nameof(DockPanelViewModel.IsBeingDocked) or nameof(DockPanelViewModel.OffersSides):
                this.UpdateLook();
                break;

            default:
                break;
        }
    }

    // The keys work wherever the focus is in the window. One panel of a window takes them: while something is moved those for
    // choosing, and otherwise the shortcuts of the dock in use. They are not on the control itself, where an application can add
    // keys of its own.
    private void UpdateKeys()
    {
        this.PanelRoot.KeyboardAccelerators.Clear();
        if (this.ViewModel?.TakesKeys == true)
        {
            foreach (var key in ManeuverKeys)
            {
                this.AddKey(key, VirtualKeyModifiers.None, viewModel => viewModel.HandleManeuverKey(key));
            }
        }
        else if (this.ViewModel?.IsInUse == true)
        {
            foreach (var (key, modifiers) in Shortcuts)
            {
                this.AddKey(key, modifiers, viewModel => !HasDockInUse(this.ActiveDockableContent) && viewModel.HandleShortcut(key, modifiers));
            }
        }
    }

    private void AddKey(VirtualKey key, VirtualKeyModifiers modifiers, Func<DockPanelViewModel, bool> handle)
    {
        var accelerator = new KeyboardAccelerator { Key = key, Modifiers = modifiers };
        accelerator.Invoked += (_, args) => args.Handled = this.ViewModel is { } viewModel && handle(viewModel);
        this.PanelRoot.KeyboardAccelerators.Add(accelerator);
    }

    private void SetPointerOver(bool isOver)
    {
        this.isPointerOver = isOver;
        this.UpdateLook();
    }

    private void UpdateLook()
    {
        // While panels are moved, only the dock that has them and the one that is aimed at stand out.
        var isMoving = this.ViewModel?.IsInDockingMode == true;
        var isMoved = this.ViewModel?.IsBeingDocked == true;

        // The buttons are for the dock under the mouse and the one in use. In a window of its own a dock has them always, because
        // they are those of the window.
        var needsButtons = this.isPointerOver || this.IsInUse;
        this.Buttons.Opacity = isMoved || this.ViewModel?.IsFloating == true || (needsButtons && !isMoving) ? 1 : 0;

        // It is set here and not by a visual state, because a new dock can be in use before it is loaded.
        var color = isMoved || (this.IsInUse && !isMoving)
            ? this.InUseColor
            : this.ViewModel?.OffersSides == true
                ? this.AimedColor
                : this.IdleColor;
        this.Outline.Stroke = color.Fill;
    }

    private void ShowTabs(UIElement tabs)
    {
        if (this.Tabs.Content is UIElement former)
        {
            former.UnregisterPropertyChangedCallback(ShownTabBoundsProperty, this.shownTabToken);
        }

        this.Tabs.Content = tabs;
        this.shownTabToken = tabs.RegisterPropertyChangedCallback(ShownTabBoundsProperty, (_, _) => this.DrawOutline());
        this.DrawOutline();
    }

    // A floating dock fills its window, and there is room only around its tabs. A title needs none, and stands in the middle.
    private void ArrangeTitleBar()
    {
        if (this.ViewModel is not { } viewModel)
        {
            return;
        }

        this.TabRow.Height = new GridLength(viewModel.IsFloating ? WindowTitleBarHeight : TitleBarHeight);
        this.TitleBar.Padding = !viewModel.IsFloating
            ? default
            : viewModel.Dockables.Count > 1
                ? new Thickness(Gap, Gap, Gap / 2, 0)
                : new Thickness(0, Gap / 2, Gap / 2, Gap / 2);

        // Shift is told only where it makes a difference.
        var several = viewModel.Dockables.Count > 1 ? "\nWith Shift: all tabs" : string.Empty;
        ToolTipService.SetToolTip(this.MoveButton, "Move" + several);
        ToolTipService.SetToolTip(this.CloseButton, "Close (Shift+Esc)" + several);

        // The window has the corners.
        var radius = viewModel.IsFloating ? 0 : DockOutline.Radius;
        this.Ground.CornerRadius = new CornerRadius(radius);
        this.ActiveDockableContent.CornerRadius = new CornerRadius(Math.Max(0, radius - 1));
        this.ActiveDockableContent.Margin = viewModel.IsFloating ? default : new Thickness(1, 0, 1, 1);
    }

    private void DrawOutline()
    {
        var size = new Size(this.PanelRoot.ActualWidth, this.PanelRoot.ActualHeight);
        if (this.ViewModel is not { } viewModel || size.Width <= WindowTitleBarHeight || size.Height <= WindowTitleBarHeight)
        {
            return;
        }

        var outline = new DockOutline(size, this.TabRow.Height.Value, this.XamlRoot?.RasterizationScale ?? 1);
        var tab = this.Tabs.Content is UIElement tabs ? GetShownTabBounds(tabs) : default;
        this.Outline.StrokeThickness = outline.Thickness;

        // One panel has no tab, and its name is a title. In a window the border is all the line it needs. It gets a tab when another
        // one is dragged over it.
        var place = this.TitleBar.Padding;
        this.Outline.Data = viewModel.Dockables.Count > 1 || tab.Width > 0
            ? outline.WithTab(place.Left + tab.Left, place.Left + tab.Right, place.Top, viewModel.IsFloating)
            : viewModel.IsFloating
                ? new RectangleGeometry { Rect = new Rect(-1, -1, size.Width + 2, size.Height + 2) }
                : outline.WithoutTab();
        this.OutlineLayer.Clip = new RectangleGeometry { Rect = new Rect(0, 0, size.Width, size.Height) };
    }

    private void ObserveScale(XamlRoot? root)
    {
        if (ReferenceEquals(root, this.observedRoot))
        {
            return;
        }

        this.observedRoot?.Changed -= this.OnXamlRootChanged;
        this.observedRoot = root;
        this.observedRoot?.Changed += this.OnXamlRootChanged;
        this.DrawOutline();
    }

    private void OnXamlRootChanged(XamlRoot sender, XamlRootChangedEventArgs args) => this.DrawOutline();

    private Rect GetBounds()
        => this.TransformToVisual(visual: null).TransformBounds(new Rect(0, 0, this.ActualWidth, this.ActualHeight));

    private void TellSize() => this.ViewModel?.OnSizeChanged(new Size(this.ActualWidth, this.ActualHeight));
}
