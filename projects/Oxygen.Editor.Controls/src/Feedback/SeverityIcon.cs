// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Controls.Feedback;

namespace Oxygen.Editor.Controls;

/// <summary>The icon of a severity: its shape and its colour both say how serious something is. Its size is
/// <see cref="Control.FontSize"/>.</summary>
[TemplateVisualState(GroupName = SeverityStates, Name = nameof(FindingSeverity.Informational))]
[TemplateVisualState(GroupName = SeverityStates, Name = nameof(FindingSeverity.Warning))]
[TemplateVisualState(GroupName = SeverityStates, Name = nameof(FindingSeverity.Error))]
public sealed partial class SeverityIcon : Control
{
    /// <summary>Identifies the <see cref="Severity"/> property.</summary>
    public static readonly DependencyProperty SeverityProperty = DependencyProperty.Register(
        nameof(Severity),
        typeof(FindingSeverity),
        typeof(SeverityIcon),
        new PropertyMetadata(FindingSeverity.Informational, static (sender, _) => ((SeverityIcon)sender).Update()));

    private const string SeverityStates = "SeverityStates";

    /// <summary>Initializes a new instance of the <see cref="SeverityIcon"/> class.</summary>
    public SeverityIcon()
    {
        this.DefaultStyleKey = typeof(SeverityIcon);
    }

    /// <summary>Gets or sets the severity.</summary>
    public FindingSeverity Severity { get => (FindingSeverity)this.GetValue(SeverityProperty); set => this.SetValue(SeverityProperty, value); }

    /// <inheritdoc />
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();
        this.Update();
    }

    private void Update() => _ = VisualStateManager.GoToState(this, this.Severity.ToString(), useTransitions: false);
}
