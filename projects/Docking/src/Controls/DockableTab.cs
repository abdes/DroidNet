// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

namespace DroidNet.Docking.Controls;

/// <summary>
/// Represents a tab within a dock panel dockable tabs control that can display an icon and a title
/// for the corresponding <see cref="Dockable"/> view.
/// </summary>
/// <remarks>
/// If the <see cref="IconConverter"/> property is not set, a default icon will be used.
/// </remarks>
[TemplatePart(Name = PartTabIconName, Type = typeof(ContentPresenter))]
[TemplatePart(Name = PartTabTitleName, Type = typeof(TextBlock))]
[TemplateVisualState(Name = StateNormal, GroupName = GroupPointerStates)]
[TemplateVisualState(Name = StatePointerOver, GroupName = GroupPointerStates)]
[TemplateVisualState(Name = StateUnselected, GroupName = GroupSelectionStates)]
[TemplateVisualState(Name = StateSelected, GroupName = GroupSelectionStates)]
public sealed partial class DockableTab : Control
{
    private const string PartTabIconName = "PartTabIcon";
    private const string PartTabTitleName = "PartTabTitle";
    private const string StateNormal = "Normal";
    private const string StatePointerOver = "PointerOver";
    private const string StateUnselected = "Unselected";
    private const string StateSelected = "Selected";
    private const string GroupPointerStates = "PointerStates";
    private const string GroupSelectionStates = "SelectionStates";

    private ContentPresenter? iconPart;
    private TextBlock? titlePart;
    private (string? Title, double Width) measuredTitle;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockableTab"/> class.
    /// </summary>
    public DockableTab()
    {
        this.DefaultStyleKey = typeof(DockableTab);

        this.PointerEntered += (_, _) => VisualStateManager.GoToState(this, StatePointerOver, useTransitions: true);
        this.PointerExited += (_, _) => VisualStateManager.GoToState(this, StateNormal, useTransitions: true);
        this.PointerPressed += (_, _) =>
        {
            if (!this.IsSelected)
            {
                this.TabActivated?.Invoke(this, EventArgs.Empty);
            }
        };
    }

    /// <summary>
    /// Occurs when the tab is activated.
    /// </summary>
    public event EventHandler? TabActivated;

    /// <summary>
    /// Measures the width that the tab needs for its icon and its whole title.
    /// </summary>
    /// <returns>The desired width of the tab.</returns>
    public double MeasureDesiredWidth()
    {
        // The bar can ask before the tab is shown.
        _ = this.ApplyTemplate();

        // Its parts are placed on whole pixels, and a title that lacks a fraction of one is cut.
        return this.iconPart is { } icon ? Math.Ceiling(icon.Margin.Left + icon.Width + icon.Margin.Right + this.MeasureTitle()) + 1 : 0;
    }

    /// <summary>
    /// Applies the control template and initializes template parts.
    /// </summary>
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();

        this.iconPart = this.GetTemplateChild(PartTabIconName) as ContentPresenter ?? throw new InvalidOperationException($"{nameof(DockableTab)} template is missing {PartTabIconName}");
        this.titlePart = this.GetTemplateChild(PartTabTitleName) as TextBlock ?? throw new InvalidOperationException($"{nameof(DockableTab)} template is missing {PartTabTitleName}");

        this.UpdateIcon();
        this.UpdateSelectionState();
    }

    // The title in the tab can be cut, so another one is measured. The bar asks at each of its layouts, and the title is mostly
    // the same.
    private double MeasureTitle()
    {
        var title = this.Dockable.TabbedTitle;
        if (!string.Equals(this.measuredTitle.Title, title, StringComparison.Ordinal))
        {
            var whole = new TextBlock { Style = this.titlePart!.Style, Text = title };
            whole.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity));

            // The desired size has the margin already.
            this.measuredTitle = (title, whole.DesiredSize.Width);
        }

        return this.measuredTitle.Width;
    }

    private void UpdateIcon()
    {
        if (this.Dockable is null || this.iconPart is null)
        {
            return;
        }

        this.iconPart.Content = this.IconConverter is { } converter
            ? converter.Convert(this.Dockable, typeof(object), parameter: null, language: null)
            : new FontIcon { Glyph = "\uF592", FontSize = 12 };
    }

    private void UpdateSelectionState()
        => _ = VisualStateManager.GoToState(this, this.IsSelected ? StateSelected : StateUnselected, useTransitions: true);
}
