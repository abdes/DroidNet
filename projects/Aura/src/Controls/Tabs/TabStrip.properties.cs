// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using DroidNet.Aura.Drag;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI.Xaml;
using Windows.Foundation;

namespace DroidNet.Aura.Controls;

/// <content>
///     A lightweight, reusable tab strip control for WinUI 3 that displays a dynamic row of tabs
///     and raises events or executes commands when tabs are invoked, selected, or closed.
/// </content>
public partial class TabStrip
{
    /// <summary>
    ///     Identifies the <see cref="TabWidthPolicy"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty TabWidthPolicyProperty =
        DependencyProperty.Register(
            nameof(TabWidthPolicy),
            typeof(TabWidthPolicy),
            typeof(TabStrip),
            new PropertyMetadata(TabWidthPolicy.Auto, OnTabWidthPolicyPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="MaxItemWidth"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty MaxItemWidthProperty =
        DependencyProperty.Register(
            nameof(MaxItemWidth),
            typeof(double),
            typeof(TabStrip),
            new PropertyMetadata(240.0, OnWidthPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="PreferredItemWidth"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty PreferredItemWidthProperty =
        DependencyProperty.Register(
            nameof(PreferredItemWidth),
            typeof(double),
            typeof(TabStrip),
            new PropertyMetadata(200.0, OnWidthPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="DragThreshold"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty DragThresholdProperty =
        DependencyProperty.Register(
            nameof(DragThreshold),
            typeof(double),
            typeof(TabStrip),
            new PropertyMetadata(DragThresholds.InitiationThreshold));

    /// <summary>
    ///     Identifies the <see cref="Items"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty ItemsProperty =
        DependencyProperty.Register(
            nameof(Items),
            typeof(ObservableCollection<TabItem>),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null));

    /// <summary>
    ///     The collection used to populate pinned tabs (left side).
    /// </summary>
    public static readonly DependencyProperty PinnedItemsViewProperty
        = DependencyProperty.Register(
            nameof(PinnedItemsView),
            typeof(IReadOnlyList<TabItem>),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null));

    /// <summary>
    ///     The collection used to populate regular tabs (scrollable host).
    /// </summary>
    public static readonly DependencyProperty RegularItemsViewProperty
        = DependencyProperty.Register(
            nameof(RegularItemsView),
            typeof(IReadOnlyList<TabItem>),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null));

    /// <summary>
    ///     Identifies the <see cref="SelectedItem"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty SelectedItemProperty =
        DependencyProperty.Register(
            nameof(SelectedItem),
            typeof(TabItem),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null, OnSelectedItemPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="SelectedIndex"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty SelectedIndexProperty =
        DependencyProperty.Register(
            nameof(SelectedIndex),
            typeof(int),
            typeof(TabStrip),
            new PropertyMetadata(-1, OnSelectedIndexPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="ScrollOnWheel"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty ScrollOnWheelProperty =
        DependencyProperty.Register(
            nameof(ScrollOnWheel),
            typeof(bool),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: true, OnScrollOnWheelPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="LoggerFactory"/> dependency property.
    ///     Hosts can provide an <see cref="ILoggerFactory"/> to enable logging for this control.
    /// </summary>
    public static readonly DependencyProperty LoggerFactoryProperty =
        DependencyProperty.Register(
            nameof(LoggerFactory),
            typeof(ILoggerFactory),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null, OnLoggerFactoryPropertyChanged));

    /// <summary>
    ///     Identifies the <see cref="DragCoordinator"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty DragCoordinatorProperty =
        DependencyProperty.Register(
            nameof(DragCoordinator),
            typeof(ITabDragCoordinator),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: null, OnDragCoordinatorPropertyChanged));

    /// <summary>Identifies the <see cref="TabSize"/> dependency property.</summary>
    public static readonly DependencyProperty TabSizeProperty =
        DependencyProperty.Register(
            nameof(TabSize),
            typeof(TabSize),
            typeof(TabStrip),
            new PropertyMetadata(TabSize.Standard, OnItemLookPropertyChanged));

    /// <summary>Identifies the <see cref="TabLook"/> dependency property.</summary>
    public static readonly DependencyProperty TabLookProperty =
        DependencyProperty.Register(
            nameof(TabLook),
            typeof(TabLook),
            typeof(TabStrip),
            new PropertyMetadata(TabLook.Filled, OnItemLookPropertyChanged));

    /// <summary>Identifies the <see cref="TabOverflow"/> dependency property.</summary>
    public static readonly DependencyProperty TabOverflowProperty =
        DependencyProperty.Register(
            nameof(TabOverflow),
            typeof(TabOverflow),
            typeof(TabStrip),
            new PropertyMetadata(TabOverflow.Scroll, OnTabOverflowPropertyChanged));

    /// <summary>Identifies the <see cref="ShowsTabButtons"/> dependency property.</summary>
    public static readonly DependencyProperty ShowsTabButtonsProperty =
        DependencyProperty.Register(
            nameof(ShowsTabButtons),
            typeof(bool),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: true, OnItemLookPropertyChanged));

    /// <summary>Identifies the <see cref="SelectedTabBounds"/> dependency property.</summary>
    public static readonly DependencyProperty SelectedTabBoundsProperty =
        DependencyProperty.Register(
            nameof(SelectedTabBounds),
            typeof(Rect),
            typeof(TabStrip),
            new PropertyMetadata(default(Rect)));

    /// <summary>Identifies the <see cref="IsInUse"/> dependency property.</summary>
    public static readonly DependencyProperty IsInUseProperty =
        DependencyProperty.Register(
            nameof(IsInUse),
            typeof(bool),
            typeof(TabStrip),
            new PropertyMetadata(defaultValue: true, OnItemLookPropertyChanged));

    /// <summary>
    ///     Gets the collection of <see cref="TabItem"/> objects displayed in the strip.
    /// </summary>
    public ObservableCollection<TabItem> Items
        => (ObservableCollection<TabItem>)this.GetValue(ItemsProperty);

    /// <summary>
    ///     Gets the collection used to populate pinned tabs (left side).
    /// </summary>
    public IReadOnlyList<TabItem>? PinnedItemsView
        => (IReadOnlyList<TabItem>?)this.GetValue(PinnedItemsViewProperty);

    /// <summary>
    ///    Gets the collection used to populate regular tabs (scrollable host).
    /// </summary>
    public IReadOnlyList<TabItem>? RegularItemsView
        => (IReadOnlyList<TabItem>?)this.GetValue(RegularItemsViewProperty);

    /// <summary>
    ///     Gets or sets the currently selected <see cref="TabItem"/> in the strip.
    /// </summary>
    public TabItem? SelectedItem
    {
        get => (TabItem?)this.GetValue(SelectedItemProperty);
        set => this.SetValue(SelectedItemProperty, value);
    }

    /// <summary>
    ///     Gets or sets the index of the currently selected tab in the <see cref="Items"/> collection.
    ///     Returns −1 if no tab is selected.
    /// </summary>
    public int SelectedIndex
    {
        get => (int)this.GetValue(SelectedIndexProperty);
        set => this.SetValue(SelectedIndexProperty, value);
    }

    /// <summary>
    ///     Gets or sets the width policy applied to tabs in the strip.
    /// </summary>
    public TabWidthPolicy TabWidthPolicy
    {
        get => (TabWidthPolicy)this.GetValue(TabWidthPolicyProperty);
        set => this.SetValue(TabWidthPolicyProperty, value);
    }

    /// <summary>
    ///     Gets or sets how much room the tabs take. It is <see cref="TabSize.Standard"/> by default.
    /// </summary>
    public TabSize TabSize
    {
        get => (TabSize)this.GetValue(TabSizeProperty);
        set => this.SetValue(TabSizeProperty, value);
    }

    /// <summary>
    ///     Gets or sets what the tabs look like. It is <see cref="TabLook.Filled"/> by default.
    /// </summary>
    public TabLook TabLook
    {
        get => (TabLook)this.GetValue(TabLookProperty);
        set => this.SetValue(TabLookProperty, value);
    }

    /// <summary>
    ///     Gets or sets what happens to the tabs that have no room. It is <see cref="TabOverflow.Scroll"/> by default.
    /// </summary>
    public TabOverflow TabOverflow
    {
        get => (TabOverflow)this.GetValue(TabOverflowProperty);
        set => this.SetValue(TabOverflowProperty, value);
    }

    /// <summary>
    ///     Gets or sets a value indicating whether a tab shows its pin and close buttons while the mouse is on it. It is
    ///     <see langword="true"/> by default.
    /// </summary>
    public bool ShowsTabButtons
    {
        get => (bool)this.GetValue(ShowsTabButtonsProperty);
        set => this.SetValue(ShowsTabButtonsProperty, value);
    }

    /// <summary>
    ///     Gets where the selected tab can be seen in the strip. It follows the tab while it is dragged along the others, and
    ///     while the strip scrolls. It is empty when the tab cannot be seen.
    /// </summary>
    public Rect SelectedTabBounds
    {
        get => (Rect)this.GetValue(SelectedTabBoundsProperty);
        private set => this.SetValue(SelectedTabBoundsProperty, value);
    }

    /// <summary>
    ///     Gets or sets a value indicating whether what the tabs belong to is in use, such as the panel that has the focus.
    ///     With a <see cref="TabLook.Plain"/> look, the selected name shows it. It is <see langword="true"/> by default.
    /// </summary>
    public bool IsInUse
    {
        get => (bool)this.GetValue(IsInUseProperty);
        set => this.SetValue(IsInUseProperty, value);
    }

    /// <summary>
    ///     Gets or sets the maximum width allowed for any tab item in the strip.
    /// </summary>
    public double MaxItemWidth
    {
        get => (double)this.GetValue(MaxItemWidthProperty);
        set => this.SetValue(MaxItemWidthProperty, value);
    }

    /// <summary>
    ///     Gets or sets the preferred width for any tab item in the strip.
    /// </summary>
    public double PreferredItemWidth
    {
        get => (double)this.GetValue(PreferredItemWidthProperty);
        set => this.SetValue(PreferredItemWidthProperty, Math.Min(value, this.MaxItemWidth));
    }

    /// <summary>
    ///     Gets or sets the minimum pointer displacement (in DIPs) required to initiate a drag
    ///     operation while pressed. This value helps prevent accidental drags from minor pointer
    ///     movements. The property enforces a minimum of 4 DIPs and always uses the absolute value.
    /// </summary>
    public double DragThreshold
    {
        get => (double)this.GetValue(DragThresholdProperty);
        set => this.SetValue(DragThresholdProperty, Math.Max(Math.Abs(value), DragThresholds.MinThresholdValue));
    }

    /// <summary>
    ///     Gets or sets a value indicating whether the mouse wheel scrolls the tab strip
    ///     when the number of tabs exceeds the available width.
    /// </summary>
    public bool ScrollOnWheel
    {
        get => (bool)this.GetValue(ScrollOnWheelProperty);
        set => this.SetValue(ScrollOnWheelProperty, value);
    }

    /// <summary>
    ///     Gets or sets the <see cref="ILoggerFactory"/> used to create a logger for this control.
    ///     Assigning the factory initializes the internal logger to a non-null instance
    ///     (falls back to <see cref="NullLogger{T}.Instance"/> if null).
    /// </summary>
    public ILoggerFactory? LoggerFactory
    {
        get => (ILoggerFactory?)this.GetValue(LoggerFactoryProperty);
        set => this.SetValue(LoggerFactoryProperty, value);
    }

    /// <summary>
    ///     Gets or sets the <see cref="TabDragCoordinator"/> that manages drag lifecycle for this strip.
    ///     This is typically set once during control initialization to the process-wide singleton coordinator.
    ///     Setting this property manages subscription to coordinator events automatically.
    /// </summary>
    public ITabDragCoordinator? DragCoordinator
    {
        get => (ITabDragCoordinator?)this.GetValue(DragCoordinatorProperty);
        set => this.SetValue(DragCoordinatorProperty, value);
    }

    private static void OnSelectedIndexPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnSelectedIndexChanged((int)e.OldValue, (int)e.NewValue);

    private static void OnTabWidthPolicyPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnTabWidthPolicyChanged((TabWidthPolicy)e.NewValue);

    private static void OnSelectedItemPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnSelectedItemChanged((TabItem?)e.OldValue, (TabItem?)e.NewValue);

    private static void OnScrollOnWheelPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnScrollOnWheelChanged((bool)e.NewValue);

    private static void OnLoggerFactoryPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnLoggerFactoryChanged((ILoggerFactory?)e.NewValue);

    private static void OnDragCoordinatorPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnDragCoordinatorChanged((ITabDragCoordinator?)e.OldValue);

    private static void OnTabOverflowPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).OnTabOverflowChanged();

    private static void OnItemLookPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).ApplyItemLook();

    private static void OnWidthPropertyChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
        => ((TabStrip)d).RecalculateAndApplyTabWidths();

    private void OnLoggerFactoryChanged(ILoggerFactory? loggerFactory)
    {
        this.logger = loggerFactory?.CreateLogger<TabStrip>() ?? NullLogger<TabStrip>.Instance;
        this.LayoutManager.LoggerFactory = loggerFactory;
    }
}
