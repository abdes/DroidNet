// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Controls;

/// <summary>
///     One issue in a list, as a card: how serious it is, what is wrong as a whole sentence, where it is, and what the user
///     can do about it. A click anywhere on the card, but on its actions, shows more about it under its header. While it is
///     being fixed, the card shows the progress.
/// </summary>
/// <remarks>
///     <para>
///     The row knows nothing of what the issue is about: its owner gives it words, actions and details, and handles them.
///     The details are made of <see cref="IssueItem"/>, which line up with the header. They are created when the row first
///     expands, so a long list does not build what nobody opened.
///     </para>
///     <para>
///     It is not built on <see cref="Expander"/>, which always shows an arrow and disables the actions in its header when it
///     cannot expand, while a row may have actions and nothing more to show.
///     </para>
/// </remarks>
[TemplatePart(Name = HeaderPartName, Type = typeof(Button))]
[TemplatePart(Name = CaptionPartName, Type = typeof(TextBlock))]
[TemplatePart(Name = BadgePartName, Type = typeof(FrameworkElement))]
[TemplatePart(Name = ActionsPartName, Type = typeof(ContentControl))]
[TemplatePart(Name = ArrowPartName, Type = typeof(FrameworkElement))]
[TemplatePart(Name = DetailsPartName, Type = typeof(ContentControl))]
[TemplatePart(Name = ProgressPartName, Type = typeof(ProgressBar))]
[TemplateVisualState(GroupName = ExpansionStates, Name = CollapsedState)]
[TemplateVisualState(GroupName = ExpansionStates, Name = ExpandedState)]
public sealed partial class IssueRow : Control
{
    private const string HeaderPartName = "PART_Header";
    private const string CaptionPartName = "PART_Caption";
    private const string BadgePartName = "PART_Badge";
    private const string ActionsPartName = "PART_Actions";
    private const string ArrowPartName = "PART_Arrow";
    private const string DetailsPartName = "PART_Details";
    private const string ProgressPartName = "PART_Progress";
    private const string ExpansionStates = "ExpansionStates";
    private const string CollapsedState = "Collapsed";
    private const string ExpandedState = "Expanded";

    private Button? header;
    private TextBlock? caption;
    private FrameworkElement? badge;
    private ContentControl? actions;
    private FrameworkElement? arrow;
    private ContentControl? details;
    private ProgressBar? progress;

    /// <summary>Initializes a new instance of the <see cref="IssueRow"/> class.</summary>
    public IssueRow()
    {
        this.DefaultStyleKey = typeof(IssueRow);
    }

    /// <summary>Gets a value indicating whether the row has details to show and is not busy.</summary>
    public bool CanExpand => this.Details is not null && !this.IsBusy;

    /// <inheritdoc />
    protected override void OnApplyTemplate()
    {
        this.header?.Click -= this.OnHeaderClick;

        base.OnApplyTemplate();
        this.header = this.GetTemplateChild(HeaderPartName) as Button;
        this.caption = this.GetTemplateChild(CaptionPartName) as TextBlock;
        this.badge = this.GetTemplateChild(BadgePartName) as FrameworkElement;
        this.actions = this.GetTemplateChild(ActionsPartName) as ContentControl;
        this.arrow = this.GetTemplateChild(ArrowPartName) as FrameworkElement;
        this.details = this.GetTemplateChild(DetailsPartName) as ContentControl;
        this.progress = this.GetTemplateChild(ProgressPartName) as ProgressBar;
        this.header?.Click += this.OnHeaderClick;

        this.Update(useTransitions: false);
    }

    /// <inheritdoc />
    protected override AutomationPeer OnCreateAutomationPeer() => new IssueRowAutomationPeer(this);

    private static Visibility VisibleWhen(bool visible) => visible ? Visibility.Visible : Visibility.Collapsed;

    private void OnHeaderClick(object sender, RoutedEventArgs args) => this.IsExpanded = !this.IsExpanded;

    private void Update(bool useTransitions)
    {
        var expanded = this.CanExpand && this.IsExpanded;
        AutomationProperties.SetName(this, $"{this.Severity}: {this.Message}");
        this.caption?.Visibility = VisibleWhen(!string.IsNullOrWhiteSpace(this.Caption));
        this.badge?.Visibility = VisibleWhen(!string.IsNullOrWhiteSpace(this.Badge));
        this.actions?.Visibility = VisibleWhen(!this.IsBusy);
        this.progress?.Visibility = VisibleWhen(this.IsBusy);
        this.details?.Content = expanded ? this.Details : null;
        this.arrow?.Visibility = VisibleWhen(this.CanExpand || this.ReservesExpander);
        this.arrow?.Opacity = this.CanExpand ? 1 : 0;
        this.UpdateHeader(expanded);
        _ = VisualStateManager.GoToState(this, expanded ? ExpandedState : CollapsedState, useTransitions);
    }

    // A header that cannot open anything is only the card's background: a click on it goes to the list, which selects.
    private void UpdateHeader(bool expanded)
    {
        if (this.header is null)
        {
            return;
        }

        this.header.IsEnabled = this.CanExpand;
        this.header.IsHitTestVisible = this.CanExpand;
        AutomationProperties.SetName(this.header, expanded ? "Show less" : "Show more");
        AutomationProperties.SetAccessibilityView(this.header, this.CanExpand ? AccessibilityView.Content : AccessibilityView.Raw);
    }
}
