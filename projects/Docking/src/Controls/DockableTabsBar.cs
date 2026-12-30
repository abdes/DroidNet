// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

namespace DroidNet.Docking.Controls;

/// <summary>
/// A container control to hold the tabs for dockables in a dock panel.
/// </summary>
/// <remarks>
/// When there is not enough room for the titles, the tabs show their icons alone, and when there is still not enough, a button
/// lists them.
/// </remarks>
[TemplatePart(Name = PartItemsRepeaterName, Type = typeof(ItemsRepeater))]
[TemplatePart(Name = PartToasterButtonName, Type = typeof(Button))]
[TemplateVisualState(Name = StateNormal, GroupName = GroupLayoutStates)]
[TemplateVisualState(Name = StateIconOnly, GroupName = GroupLayoutStates)]
[TemplateVisualState(Name = StateCollapsed, GroupName = GroupLayoutStates)]
public sealed partial class DockableTabsBar : Control
{
    private const string PartItemsRepeaterName = "PartItemsRepeater";
    private const string PartToasterButtonName = "PartToasterButton";
    private const string StateNormal = "Normal";
    private const string StateIconOnly = "IconOnly";
    private const string StateCollapsed = "Collapsed";
    private const string GroupLayoutStates = "LayoutStates";

    private ItemsRepeater? itemsRepeater;
    private Button? toasterButton;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockableTabsBar"/> class.
    /// </summary>
    public DockableTabsBar()
    {
        this.DefaultStyleKey = typeof(DockableTabsBar);
        this.LayoutUpdated += (_, _) => this.UpdateShownTabBounds();
    }

    /// <inheritdoc/>
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();

        this.SetupItemsRepeaterPart();
        this.toasterButton = this.GetTemplateChild(PartToasterButtonName) as Button;

        this.UpdateSelectionStates();
    }

    /// <inheritdoc/>
    protected override Size MeasureOverride(Size availableSize)
    {
        this.AdjustLayout(availableSize);
        return base.MeasureOverride(availableSize);
    }

    private void SetupItemsRepeaterPart()
    {
        this.itemsRepeater?.ElementPrepared -= this.OnElementPrepared;
        this.itemsRepeater?.ElementClearing -= this.OnElementClearing;

        this.itemsRepeater = this.GetTemplateChild(PartItemsRepeaterName) as ItemsRepeater
            ?? throw new InvalidOperationException($"{nameof(DockableTabsBar)} control requires an {nameof(ItemsRepeater)} part named `{PartItemsRepeaterName}`");

        this.itemsRepeater.ElementPrepared += this.OnElementPrepared;
        this.itemsRepeater.ElementClearing += this.OnElementClearing;
        this.itemsRepeater.ItemsSource = this.Dockables;
    }

    private void OnElementPrepared(ItemsRepeater sender, ItemsRepeaterElementPreparedEventArgs args)
    {
        if (args.Element is DockableTab tab)
        {
            tab.TabActivated += this.OnTabClicked;
            tab.IsSelected = tab.Dockable == this.ActiveDockable;
            tab.IconConverter = this.IconConverter;
        }
    }

    private void OnElementClearing(ItemsRepeater sender, ItemsRepeaterElementClearingEventArgs args)
    {
        if (args.Element is DockableTab tab)
        {
            tab.TabActivated -= this.OnTabClicked;
        }
    }

    private void OnTabClicked(object? sender, EventArgs args)
    {
        if (sender is DockableTab tab)
        {
            this.ActiveDockable = tab.Dockable;
        }
    }

    // The tabs that are prepared later are right from the start.
    private void UpdateTabs(Action<DockableTab> update)
    {
        for (var index = 0; index < (this.itemsRepeater?.ItemsSourceView?.Count ?? 0); index++)
        {
            if (this.itemsRepeater!.TryGetElement(index) is DockableTab tab)
            {
                update(tab);
            }
        }
    }

    private void UpdateSelectionStates()
    {
        this.UpdateTabs(tab => tab.IsSelected = tab.Dockable == this.ActiveDockable);
        this.UpdateShownTabBounds();
    }

    // The dock draws its line around the tab.
    private void UpdateShownTabBounds()
    {
        var bounds = default(Rect);
        var index = this.Dockables?.IndexOf(this.ActiveDockable) ?? -1;
        if (index >= 0
            && this.Dockables!.Count > 1
            && this.itemsRepeater is { Visibility: Visibility.Visible } repeater
            && repeater.TryGetElement(index) is DockableTab { IsLoaded: true } tab)
        {
            bounds = tab.TransformToVisual(this).TransformBounds(new Rect(0, 0, tab.ActualWidth, tab.ActualHeight));
        }

        if (DockPanel.GetShownTabBounds(this) != bounds)
        {
            DockPanel.SetShownTabBounds(this, bounds);
        }
    }

    // The bar asks at each of its layouts, and the list is mostly the same.
    private void ListDockables()
    {
        if (this.toasterButton?.Flyout is not MenuFlyout flyout)
        {
            return;
        }

        if (!flyout.Items.Select(item => item.Tag).SequenceEqual(this.Dockables))
        {
            flyout.Items.Clear();
            foreach (var dockable in this.Dockables)
            {
                flyout.Items.Add(new MenuFlyoutItem { Tag = dockable, Command = new RelayCommand(() => this.ActiveDockable = dockable) });
            }
        }

        foreach (var item in flyout.Items.OfType<MenuFlyoutItem>())
        {
            item.Text = ((IDockable)item.Tag).Title;
        }
    }

    /// <summary>
    /// Adjusts the layout of the dockable tabs based on the available size.
    /// </summary>
    /// <param name="availableSize">The available size for the layout.</param>
    /// <remarks>
    /// The layout mode is chosen based on the available width and the number of dockable entities.
    /// </remarks>
    private void AdjustLayout(Size availableSize)
    {
        if (this.itemsRepeater?.ItemsSource is null)
        {
            return;
        }

        // Create a new tabs layout using our current compact style state, and store the new
        // state after the layout does its first pass.
        var layout = new TabsLayout(this.itemsRepeater, availableSize) { IsCompact = this.IsCompact };
        this.IsCompact = layout.InitializeTabWidths();

        if (layout.ShouldCollapse)
        {
            this.ListDockables();
            _ = VisualStateManager.GoToState(this, StateCollapsed, useTransitions: true);
            return;
        }

        if (layout.IsCompact)
        {
            _ = VisualStateManager.GoToState(this, StateIconOnly, useTransitions: true);
            return;
        }

        layout.DistributeUnusedSpace();
        _ = VisualStateManager.GoToState(this, StateNormal, useTransitions: true);
    }

    /// <summary>
    /// Manages the layout of dockable tabs within the <see cref="DockableTabsBar"/> control.
    /// </summary>
    /// <remarks>
    /// The <see cref="TabsLayout"/> class is responsible for calculating and adjusting the widths of dockable tabs
    /// based on the available space. It determines whether the tabs should be displayed in normal, icon-only, or collapsed mode.
    /// </remarks>
    private sealed class TabsLayout
    {
        /// <summary>
        /// The minimum width for a tab.
        /// </summary>
        public const double MinTabWidth = 30;

        private readonly ItemsRepeater itemsRepeater;
        private readonly int itemCount;
        private readonly double availableWidth;
        private readonly double maxTabWidth;

        private readonly Dictionary<int, ItemMeasurementData> itemMeasurements = [];
        private double totalDesiredWidth;
        private double totalMinWidth;

        /// <summary>
        /// Initializes a new instance of the <see cref="TabsLayout"/> class.
        /// </summary>
        /// <param name="itemsRepeater">The <see cref="ItemsRepeater"/> that contains the dockable tabs.</param>
        /// <param name="availableSize">The available size for the layout.</param>
        public TabsLayout(ItemsRepeater itemsRepeater, Size availableSize)
        {
            this.itemsRepeater = itemsRepeater;
            this.availableWidth = availableSize.Width;
            this.itemCount = ((ReadOnlyObservableCollection<IDockable>)itemsRepeater.ItemsSource).Count;
            this.maxTabWidth = availableSize.Width / this.itemCount;
        }

        /// <summary>
        /// Gets or sets a value indicating whether the tabs are in compact mode. This property must
        /// be initialized with the current layout mode of the <see cref="DockableTabsBar"/>
        /// control, and will be updated by the <see cref="TabsLayout"/> after finishing its
        /// <see cref="InitializeTabWidths">initial pass</see>.
        /// </summary>
        public required bool IsCompact { get; set; }

        /// <summary>
        /// Gets a value indicating whether the tabs should be collapsed.
        /// </summary>
        public bool ShouldCollapse => this.totalMinWidth > this.availableWidth;

        /// <summary>
        /// Initializes the widths of the dockable tabs based on the available space and the desired widths of the tabs.
        /// </summary>
        /// <remarks>
        /// This method determines, based on the available space and the number of tabs, whether the
        /// tabs bar should be collapsed, compact or normal, and calculates the initial widths of
        /// the dockable tabs, using their desired width and the maximum width they can fairly
        /// occupy in the bar. The calculated widths and other measurement data are stored for
        /// further layout adjustments in the <see cref="DistributeUnusedSpace">second pass</see>.
        /// </remarks>
        /// <returns><see langword="true"/> if the tabs are in compact mode; otherwise, <see langword="false"/>.</returns>
        public bool InitializeTabWidths()
        {
            this.IsCompact = this.maxTabWidth < MinTabWidth * 2;

            for (var i = 0; i < this.itemCount; i++)
            {
                var element = this.itemsRepeater.TryGetElement(i);
                if (element is DockableTab tab)
                {
                    tab.IsCompact = this.IsCompact;
                    var desiredWidth = tab.MeasureDesiredWidth();
                    var initialWidth = tab.IsCompact ? MinTabWidth : Math.Min(this.maxTabWidth, desiredWidth);
                    tab.Width = initialWidth;
                    tab.TextTrimming = initialWidth < desiredWidth ? TextTrimming.CharacterEllipsis : TextTrimming.None;

                    this.itemMeasurements[i] = new ItemMeasurementData
                    {
                        DesiredWidth = desiredWidth,
                        CurrentWidth = initialWidth,
                    };

                    this.totalDesiredWidth += initialWidth;
                    this.totalMinWidth += MinTabWidth;
                }
            }

            return this.IsCompact;
        }

        /// <summary>
        /// Distributes any unused space among the tabs that need it.
        /// </summary>
        /// <remarks>
        /// The tabs get it in their order. One that has its desired width gets none, and one that is still narrower afterwards has
        /// an ellipsis in its title.
        /// </remarks>
        public void DistributeUnusedSpace()
        {
            var unusedSpace = this.availableWidth - this.totalDesiredWidth;
            for (var i = 0; i < this.itemCount && unusedSpace > 0; i++)
            {
                if (this.itemsRepeater.TryGetElement(i) is DockableTab tab
                    && this.itemMeasurements[i] is var itemData
                    && itemData.CurrentWidth < itemData.DesiredWidth)
                {
                    var additionalWidth = Math.Min(unusedSpace, itemData.DesiredWidth - itemData.CurrentWidth);
                    itemData.CurrentWidth += additionalWidth;
                    tab.Width = itemData.CurrentWidth;
                    tab.TextTrimming = itemData.CurrentWidth < itemData.DesiredWidth ? TextTrimming.CharacterEllipsis : TextTrimming.None;
                    unusedSpace -= additionalWidth;
                }
            }
        }

        /// <summary>
        /// Stores measurement data for a tab item.
        /// </summary>
        private sealed class ItemMeasurementData
        {
            /// <summary>
            /// Gets or sets the desired width of the tab item.
            /// </summary>
            public double DesiredWidth { get; set; }

            /// <summary>
            /// Gets or sets the current width of the tab item.
            /// </summary>
            public double CurrentWidth { get; set; }
        }
    }
}
