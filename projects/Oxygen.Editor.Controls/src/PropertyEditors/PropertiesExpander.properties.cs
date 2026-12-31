// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Controls;

/// <summary>
///     Provides dependency properties and property change logic for the PropertiesExpander control.
/// </summary>
public partial class PropertiesExpander
{
    /// <summary>Identifies the independent actions displayed before the disclosure.</summary>
    public static readonly DependencyProperty HeaderActionsProperty = DependencyProperty.Register(
        nameof(HeaderActions), typeof(object), typeof(PropertiesExpander), new PropertyMetadata(defaultValue: null));

    /// <summary>Identifies the width below which header content moves under the title.</summary>
    public static readonly DependencyProperty HeaderWrapThresholdProperty = DependencyProperty.Register(
        nameof(HeaderWrapThreshold), typeof(double), typeof(PropertiesExpander), new PropertyMetadata(400d, OnHeaderLayoutPropertyChanged));

    /// <summary>Identifies the width below which the header icon hides.</summary>
    public static readonly DependencyProperty HeaderIconThresholdProperty = DependencyProperty.Register(
        nameof(HeaderIconThreshold), typeof(double), typeof(PropertiesExpander), new PropertyMetadata(300d, OnHeaderLayoutPropertyChanged));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="Header"/> property.
    /// </summary>
    public static readonly DependencyProperty HeaderProperty = DependencyProperty.Register(
        nameof(Header),
        typeof(object),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null, (d, e) => ((PropertiesExpander)d).OnHeaderPropertyChanged(e.OldValue, e.NewValue)));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="Description"/> property.
    /// </summary>
    public static readonly DependencyProperty DescriptionProperty = DependencyProperty.Register(
        nameof(Description),
        typeof(object),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null, (d, e) => ((PropertiesExpander)d).OnDescriptionPropertyChanged(e.OldValue, e.NewValue)));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="HeaderIcon"/> property.
    /// </summary>
    public static readonly DependencyProperty HeaderIconProperty = DependencyProperty.Register(
        nameof(HeaderIcon),
        typeof(IconElement),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null, (d, e) => ((PropertiesExpander)d).OnHeaderIconPropertyChanged((IconElement)e.OldValue, (IconElement)e.NewValue)));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="Content"/> property.
    /// </summary>
    public static readonly DependencyProperty ContentProperty = DependencyProperty.Register(
        nameof(Content),
        typeof(object),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null, OnHeaderLayoutPropertyChanged));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="IsExpanded"/> property.
    /// </summary>
    public static readonly DependencyProperty IsExpandedProperty = DependencyProperty.Register(
        nameof(IsExpanded),
        typeof(bool),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: false, (d, e) => ((PropertiesExpander)d).OnIsExpandedPropertyChanged((bool)e.OldValue, (bool)e.NewValue)));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="ItemsHeader"/> property.
    /// </summary>
    public static readonly DependencyProperty ItemsHeaderProperty = DependencyProperty.Register(
        nameof(ItemsHeader),
        typeof(UIElement),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="ItemsFooter"/> property.
    /// </summary>
    public static readonly DependencyProperty ItemsFooterProperty = DependencyProperty.Register(
        nameof(ItemsFooter),
        typeof(UIElement),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null));

    /// <summary>
    /// The backing <see cref="DependencyProperty"/> for the <see cref="Items"/> property.
    /// </summary>
    public static readonly DependencyProperty ItemsProperty = DependencyProperty.Register(
        nameof(Items),
        typeof(IList<object>),
        typeof(PropertiesExpander),
        new PropertyMetadata(defaultValue: null));

    ///// <summary>
    ///// The backing <see cref="DependencyProperty"/> for the <see cref="ActionIcon"/> property.
    ///// </summary>
    // public static readonly DependencyProperty ActionIconProperty = DependencyProperty.Register(
    //    nameof(ActionIcon),
    //    typeof(IconElement),
    //    typeof(PropertiesExpander),
    //    new PropertyMetadata(defaultValue: "\ue974"));

    ///// <summary>
    ///// The backing <see cref="DependencyProperty"/> for the <see cref="ActionIconToolTip"/> property.
    ///// </summary>
    // public static readonly DependencyProperty ActionIconToolTipProperty = DependencyProperty.Register(
    //    nameof(ActionIconToolTip),
    //    typeof(string),
    //    typeof(PropertiesExpander),
    //    new PropertyMetadata(defaultValue: null));

    ///// <summary>
    ///// The backing <see cref="DependencyProperty"/> for the <see cref="IsActionIconVisible"/> property.
    ///// </summary>
    // public static readonly DependencyProperty IsActionIconVisibleProperty = DependencyProperty.Register(
    //    nameof(IsActionIconVisible),
    //    typeof(bool),
    //    typeof(PropertiesExpander),
    //    new PropertyMetadata(defaultValue: true, (d, e) => ((PropertiesExpander)d).OnIsActionIconVisiblePropertyChanged((bool)e.OldValue, (bool)e.NewValue)));

    ///// <summary>
    ///// The backing <see cref="DependencyProperty"/> for the <see cref="IsClickEnabled"/> property.
    ///// </summary>
    // public static readonly DependencyProperty IsClickEnabledProperty = DependencyProperty.Register(
    //    nameof(IsClickEnabled),
    //    typeof(bool),
    //    typeof(PropertiesExpander),
    //    new PropertyMetadata(defaultValue: false, (d, e) => ((PropertiesExpander)d).OnIsClickEnabledPropertyChanged((bool)e.OldValue, (bool)e.NewValue)));

    /// <summary>Gets or sets independent section actions, such as Reset.</summary>
    public object? HeaderActions
    {
        get => this.GetValue(HeaderActionsProperty);
        set => this.SetValue(HeaderActionsProperty, value);
    }

    /// <summary>Gets or sets the width, in device-independent pixels, below which <see cref="Content"/> moves under
    /// the title and stretches across the header.</summary>
    /// <remarks>Compared with the width the parent offers the expander, so the choice never changes that width.</remarks>
    public double HeaderWrapThreshold
    {
        get => (double)this.GetValue(HeaderWrapThresholdProperty);
        set => this.SetValue(HeaderWrapThresholdProperty, value);
    }

    /// <summary>Gets or sets the width, in device-independent pixels, below which the <see cref="HeaderIcon"/>
    /// hides, leaving the title the room.</summary>
    /// <remarks>Compared with the width the parent offers the expander, so the choice never changes that width.</remarks>
    public double HeaderIconThreshold
    {
        get => (double)this.GetValue(HeaderIconThresholdProperty);
        set => this.SetValue(HeaderIconThresholdProperty, value);
    }

    /// <summary>
    /// Gets or sets the Header.
    /// </summary>
    /// <summary>
    /// Gets or sets the header content for the expander.
    /// </summary>
    public object Header
    {
        get => this.GetValue(HeaderProperty);
        set => this.SetValue(HeaderProperty, value);
    }

    /// <summary>
    /// Gets or sets the main content displayed within the expander, or <see langword="null"/> when the
    /// section shows only its header and items.
    /// </summary>
    public object? Content
    {
        get => this.GetValue(ContentProperty);
        set => this.SetValue(ContentProperty, value);
    }

    /// <summary>
    /// Gets or sets the ItemsFooter.
    /// </summary>
    /// <summary>
    /// Gets or sets the UI element displayed as the header for the items section.
    /// </summary>
    public UIElement ItemsHeader
    {
        get => (UIElement)this.GetValue(ItemsHeaderProperty);
        set => this.SetValue(ItemsHeaderProperty, value);
    }

    /// <summary>
    /// Gets or sets the ItemsFooter.
    /// </summary>
    /// <summary>
    /// Gets or sets the UI element displayed as the footer for the items section.
    /// </summary>
    public UIElement ItemsFooter
    {
        get => (UIElement)this.GetValue(ItemsFooterProperty);
        set => this.SetValue(ItemsFooterProperty, value);
    }

    /// <summary>
    /// Gets the collection of items displayed in the expander.
    /// </summary>
    public IList<object> Items
    {
        get => (IList<object>)this.GetValue(ItemsProperty);
        private set => this.SetValue(ItemsProperty, value);
    }

    /// <summary>
    /// Gets or sets the Description.
    /// </summary>
    /// <summary>
    /// Gets or sets the description content for the expander, typically shown below the header.
    /// </summary>
    public object Description
    {
        get => this.GetValue(DescriptionProperty);
        set => this.SetValue(DescriptionProperty, value);
    }

    /// <summary>
    /// Gets or sets the HeaderIcon.
    /// </summary>
    /// <summary>
    /// Gets or sets the icon displayed alongside the header.
    /// </summary>
    public IconElement? HeaderIcon
    {
        get => (IconElement)this.GetValue(HeaderIconProperty);
        set => this.SetValue(HeaderIconProperty, value);
    }

    /// <summary>
    /// Gets or sets a value indicating whether gets or sets the IsExpanded state.
    /// </summary>
    /// <summary>
    /// Gets or sets a value indicating whether the expander is currently expanded.
    /// </summary>
    public bool IsExpanded
    {
        get => (bool)this.GetValue(IsExpandedProperty);
        set => this.SetValue(IsExpandedProperty, value);
    }

    ///// <summary>
    ///// Gets or sets the icon that is shown when IsClickEnabled is set to true.
    ///// </summary>
    // public IconElement ActionIcon
    // {
    //    get => (IconElement)this.GetValue(ActionIconProperty);
    //    set => this.SetValue(ActionIconProperty, value);
    // }

    ///// <summary>
    ///// Gets or sets the tooltip of the ActionIcon.
    ///// </summary>
    // public string ActionIconToolTip
    // {
    //    get => (string)this.GetValue(ActionIconToolTipProperty);
    //    set => this.SetValue(ActionIconToolTipProperty, value);
    // }

    ///// <summary>
    ///// Gets or sets a value indicating whether gets or sets if the ActionIcon is shown.
    ///// </summary>
    // public bool IsActionIconVisible
    // {
    //    get => (bool)this.GetValue(IsActionIconVisibleProperty);
    //    set => this.SetValue(IsActionIconVisibleProperty, value);
    // }

    ///// <summary>
    ///// Gets or sets a value indicating whether gets or sets if the card can be clicked.
    ///// </summary>
    // public bool IsClickEnabled
    // {
    //    get => (bool)this.GetValue(IsClickEnabledProperty);
    //    set => this.SetValue(IsClickEnabledProperty, value);
    // }

    /// <summary>
    /// Called when the <see cref="IsExpanded"/> property changes. Raises <see cref="Expanded"/> or <see cref="Collapsed"/> events.
    /// </summary>
    /// <param name="oldValue">The previous value of <see cref="IsExpanded"/>.</param>
    /// <param name="newValue">The new value of <see cref="IsExpanded"/>.</param>
    protected virtual void OnIsExpandedPropertyChanged(bool oldValue, bool newValue)
    {
        this.expander?.IsExpanded = newValue;
        if (newValue)
        {
            this.Expanded?.Invoke(this, EventArgs.Empty);
        }
        else
        {
            this.Collapsed?.Invoke(this, EventArgs.Empty);
        }
    }

    // protected virtual void OnIsClickEnabledPropertyChanged(bool oldValue, bool newValue) => this.OnIsClickEnabledChanged();

    /// <summary>
    /// Called when the <see cref="HeaderIcon"/> property changes.
    /// </summary>
    /// <param name="oldValue">The previous icon value.</param>
    /// <param name="newValue">The new icon value.</param>
    protected virtual void OnHeaderIconPropertyChanged(IconElement oldValue, IconElement newValue) => this.InvalidateMeasure();

    /// <summary>
    /// Called when the <see cref="Header"/> property changes.
    /// </summary>
    /// <param name="oldValue">The previous header value.</param>
    /// <param name="newValue">The new header value.</param>
    protected virtual void OnHeaderPropertyChanged(object oldValue, object newValue) => this.OnHeaderChanged();

    /// <summary>
    /// Called when the <see cref="Description"/> property changes.
    /// </summary>
    /// <param name="oldValue">The previous description value.</param>
    /// <param name="newValue">The new description value.</param>
    protected virtual void OnDescriptionPropertyChanged(object oldValue, object newValue) => this.OnDescriptionChanged();

    // protected virtual void OnIsActionIconVisiblePropertyChanged(bool oldValue, bool newValue) => this.OnActionIconChanged();

    // The content and the thresholds decide the header's layout, which the next measure applies.
    private static void OnHeaderLayoutPropertyChanged(DependencyObject sender, DependencyPropertyChangedEventArgs args)
        => ((PropertiesExpander)sender).InvalidateMeasure();
}
