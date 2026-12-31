// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace Oxygen.Editor.Controls;

/// <summary>
///     Comes back open or closed as the user left it.
/// </summary>
public partial class PropertiesExpander
{
    /// <summary>
    ///     Identifies the attached property of a panel that says where the sections in it are kept. A section outside such a
    ///     panel, or without a <see cref="SectionName"/>, is not kept.
    /// </summary>
    public static readonly DependencyProperty KeptInProperty = DependencyProperty.RegisterAttached(
        "KeptIn", typeof(OpenSections), typeof(PropertiesExpander), new PropertyMetadata(defaultValue: null));

    private Expander? expander;
    private long expanderToken;
    private bool isShown;

    /// <summary>
    ///     Gets or sets the name under which the section is kept, such as <c>Material.Textures</c>. Sections with the same name
    ///     are one to the user: each opens as they last left any of them.
    /// </summary>
    public string? SectionName { get; set; }

    /// <summary>Gets where the sections in a panel are kept.</summary>
    /// <param name="panel">The panel.</param>
    /// <returns>Where they are kept, or <see langword="null"/>.</returns>
    public static OpenSections? GetKeptIn(DependencyObject panel)
    {
        ArgumentNullException.ThrowIfNull(panel);
        return (OpenSections?)panel.GetValue(KeptInProperty);
    }

    /// <summary>Sets where the sections in a panel are kept.</summary>
    /// <param name="panel">The panel.</param>
    /// <param name="value">Where they are kept, or <see langword="null"/>.</param>
    public static void SetKeptIn(DependencyObject panel, OpenSections? value)
    {
        ArgumentNullException.ThrowIfNull(panel);
        panel.SetValue(KeptInProperty, value);
    }

    // The template's expander has the header that the user presses. What it changes on its own is their choice; what the code
    // changes, such as to reveal a field, reaches it from here and is not kept.
    private void FollowExpander()
    {
        this.expander?.UnregisterPropertyChangedCallback(Expander.IsExpandedProperty, this.expanderToken);
        this.expander = this.GetTemplateChild(ExpanderPartName) as Expander;
        if (this.expander is { } part)
        {
            part.IsExpanded = this.IsExpanded;
            this.expanderToken = part.RegisterPropertyChangedCallback(Expander.IsExpandedProperty, this.OnExpanderChanged);
        }
    }

    private void OnExpanderChanged(DependencyObject sender, DependencyProperty property)
    {
        var isOpen = ((Expander)sender).IsExpanded;
        if (isOpen == this.IsExpanded)
        {
            return;
        }

        this.IsExpanded = isOpen;
        if (this.SectionName is { } name)
        {
            this.FindKeptIn()?.Keep(name, isOpen);
        }
    }

    // Only the first time it shows: afterwards the section has the state it has.
    private async void OnLoaded(object sender, RoutedEventArgs args)
    {
        if (this.isShown)
        {
            return;
        }

        this.isShown = true;
        if (this.SectionName is { } name && this.FindKeptIn() is { } sections && await sections.IsOpenAsync(name).ConfigureAwait(true) is { } isOpen)
        {
            this.IsExpanded = isOpen;
        }
    }

    private OpenSections? FindKeptIn()
    {
        for (var ancestor = VisualTreeHelper.GetParent(this); ancestor is not null; ancestor = VisualTreeHelper.GetParent(ancestor))
        {
            if (GetKeptIn(ancestor) is { } sections)
            {
                return sections;
            }
        }

        return null;
    }
}
