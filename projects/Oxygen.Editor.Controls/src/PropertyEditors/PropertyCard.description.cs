// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Controls;

/// <content>
/// What a property is for. The row's tooltip tells it, so that the row keeps its height and its layout, and assistive
/// technology reads it as the row's help text.
/// </content>
public partial class PropertyCard
{
    /// <summary>Identifies what the property is for.</summary>
    public static readonly DependencyProperty DescriptionProperty = DependencyProperty.Register(
        nameof(Description), typeof(string), typeof(PropertyCard), new PropertyMetadata(string.Empty, OnToolTipChanged));

    private TextBlock? label;
    private bool isDescribed;

    /// <summary>Gets or sets what the property is for, and what else there is to know of it; empty for nothing.</summary>
    /// <remarks>The editor is what gets the focus: whoever creates it gives it the same help text.</remarks>
    public string Description { get => (string)this.GetValue(DescriptionProperty); set => this.SetValue(DescriptionProperty, value); }

    private static void OnToolTipChanged(DependencyObject sender, DependencyPropertyChangedEventArgs args)
        => ((PropertyCard)sender).UpdateToolTip();

    // Without a description, the tooltip of the label repeats it: a narrow row cuts it off.
    private void UpdateToolTip()
    {
        var hasDescription = !string.IsNullOrEmpty(this.Description);

        // The owner of a row without a description may have given it a tooltip of its own.
        if (hasDescription || this.isDescribed)
        {
            AutomationProperties.SetHelpText(this, this.Description);
            ToolTipService.SetToolTip(this, hasDescription ? this.Description : null);
            this.isDescribed = hasDescription;
        }

        if (this.label is { } text)
        {
            ToolTipService.SetToolTip(text, hasDescription ? null : this.PropertyName);
        }
    }
}
