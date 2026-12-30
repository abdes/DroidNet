// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Windows.Foundation;

namespace DroidNet.Aura.Controls;

/// <content>
///     The list of the tabs that have no room in the row.
/// </content>
public partial class TabStrip
{
    private Button? listButton;
    private List<TabItem> listedTabs = [];

    /// <summary>
    ///     Gets how much of the strip is in use, from its left end: the tabs that are seen, and the button that lists the others.
    /// </summary>
    public double UsedWidth
    {
        get
        {
            var seen = this.realizedItems.Select(info => info.Element).Where(element => element.Visibility == Visibility.Visible);
            if (this.listButton is { Visibility: Visibility.Visible } button)
            {
                seen = seen.Append(button);
            }

            var used = seen.Select(element => element.TransformToVisual(this).TransformPoint(new Point(element.ActualWidth, 0)).X).DefaultIfEmpty(0).Max();
            return Math.Clamp(used, 0, this.ActualWidth);
        }
    }

    /// <summary>
    ///     Gets the width that the strip needs to show the whole name of any tab that is selected, while the others are in the
    ///     list. It is 0 when the tabs scroll.
    /// </summary>
    public double LeastWidth { get; private set; }

    [MemberNotNullWhen(true, nameof(listButton))]
    private bool ListsTabs => this.TabOverflow == TabOverflow.List && this.TabWidthPolicy == TabWidthPolicy.Compact && this.listButton is not null;

    // The parent is what has a place in the row.
    private static void SetListed(TabStripItem tab, bool isListed)
    {
        if (tab.Parent is UIElement container)
        {
            container.Visibility = isListed ? Visibility.Collapsed : Visibility.Visible;
        }
    }

    private void InitializeListButtonPart()
    {
        this.listButton?.Click -= this.OnListButtonClick;
        this.listButton = this.GetTemplatePart<Button>(PartListButtonName);
        this.listButton?.Click += this.OnListButtonClick;
    }

    private void OnTabOverflowChanged()
    {
        foreach (var tab in this.CollectPreparedContainers().Values)
        {
            tab.UpdateMinWidth();
        }

        this.RecalculateAndApplyTabWidths();
        this.UpdateOverflowButtonVisibility();
    }

    private void UpdateListButton(LayoutResult result)
    {
        if (!this.ListsTabs)
        {
            this.listedTabs = [];
            _ = this.listButton?.Visibility = Visibility.Collapsed;
            return;
        }

        // A tab that was never prepared has no output, and is not seen either.
        var seen = result.Items.Where(output => !output.IsListed).Select(output => output.Index).ToHashSet();
        this.listedTabs = this.Items.Where((_, index) => !seen.Contains(index)).ToList();
        this.listButton.Visibility = this.listedTabs.Count == 0 ? Visibility.Collapsed : Visibility.Visible;

        // The room between tabs is there for those of the list too.
        var spacing = (this.regularItemsRepeater?.Layout as StackLayout)?.Spacing ?? 0;
        this.listButton.Margin = new Thickness(result.SumRegularWidth + (spacing * result.Items.Count(output => !output.IsPinned)), 0, 0, 0);

        var name = string.Create(CultureInfo.CurrentCulture, $"{this.listedTabs.Count} more {(this.listedTabs.Count == 1 ? "tab" : "tabs")}");
        AutomationProperties.SetName(this.listButton, name);
        ToolTipService.SetToolTip(this.listButton, name);

        // The strip may have scrolled before.
        if (this.scrollHost?.HorizontalOffset > 0)
        {
            _ = this.scrollHost.ChangeView(0, verticalOffset: null, zoomFactor: null, disableAnimation: true);
        }
    }

    private void OnListButtonClick(object sender, RoutedEventArgs args)
    {
        // It can be larger than a small window.
        var flyout = new MenuFlyout { Placement = FlyoutPlacementMode.BottomEdgeAlignedLeft, ShouldConstrainToRootBounds = false };
        foreach (var tab in this.listedTabs)
        {
            var item = new MenuFlyoutItem { Text = tab.Header, Icon = tab.Icon?.CreateIconElement() };
            item.Click += (_, _) => this.ActivateTab(tab);
            flyout.Items.Add(item);
        }

        flyout.ShowAt(this.listButton);
    }
}
