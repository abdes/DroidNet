// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls.Primitives;
using Oxygen.Editor.Controls.Feedback;

namespace Oxygen.Editor.Controls;

/// <summary>A toggle that shows or hides the findings of one severity in a list: the severity's icon and how many there
/// are. It is quiet while it is on, as it usually is, and dim while it hides something.</summary>
public sealed partial class SeverityFilter : ToggleButton
{
    /// <summary>Identifies the <see cref="Severity"/> property.</summary>
    public static readonly DependencyProperty SeverityProperty = DependencyProperty.Register(
        nameof(Severity),
        typeof(FindingSeverity),
        typeof(SeverityFilter),
        new PropertyMetadata(FindingSeverity.Informational));

    /// <summary>Initializes a new instance of the <see cref="SeverityFilter"/> class.</summary>
    public SeverityFilter()
    {
        this.DefaultStyleKey = typeof(SeverityFilter);
    }

    /// <summary>Gets or sets the severity the toggle shows or hides.</summary>
    public FindingSeverity Severity { get => (FindingSeverity)this.GetValue(SeverityProperty); set => this.SetValue(SeverityProperty, value); }
}
