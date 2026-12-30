// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Controls.Feedback;

namespace Oxygen.Editor.Controls;

/// <summary>The properties of an <see cref="IssueRow"/>.</summary>
public sealed partial class IssueRow
{
    /// <summary>Identifies the <see cref="Severity"/> property.</summary>
    public static readonly DependencyProperty SeverityProperty = Register<FindingSeverity>(nameof(Severity), FindingSeverity.Informational);

    /// <summary>Identifies the <see cref="Message"/> property.</summary>
    public static readonly DependencyProperty MessageProperty = Register<string>(nameof(Message), string.Empty);

    /// <summary>Identifies the <see cref="Caption"/> property.</summary>
    public static readonly DependencyProperty CaptionProperty = Register<string>(nameof(Caption), string.Empty);

    /// <summary>Identifies the <see cref="Badge"/> property.</summary>
    public static readonly DependencyProperty BadgeProperty = Register<string>(nameof(Badge), string.Empty);

    /// <summary>Identifies the <see cref="Actions"/> property.</summary>
    public static readonly DependencyProperty ActionsProperty = Register<object>(nameof(Actions), defaultValue: null);

    /// <summary>Identifies the <see cref="ActionsTemplateSelector"/> property.</summary>
    public static readonly DependencyProperty ActionsTemplateSelectorProperty = Register<DataTemplateSelector>(nameof(ActionsTemplateSelector), defaultValue: null);

    /// <summary>Identifies the <see cref="Details"/> property.</summary>
    public static readonly DependencyProperty DetailsProperty = Register<object>(nameof(Details), defaultValue: null);

    /// <summary>Identifies the <see cref="DetailsTemplateSelector"/> property.</summary>
    public static readonly DependencyProperty DetailsTemplateSelectorProperty = Register<DataTemplateSelector>(nameof(DetailsTemplateSelector), defaultValue: null);

    /// <summary>Identifies the <see cref="IsExpanded"/> property.</summary>
    public static readonly DependencyProperty IsExpandedProperty = Register<bool>(nameof(IsExpanded), defaultValue: false);

    /// <summary>Identifies the <see cref="ReservesExpander"/> property.</summary>
    public static readonly DependencyProperty ReservesExpanderProperty = Register<bool>(nameof(ReservesExpander), defaultValue: false);

    /// <summary>Identifies the <see cref="IsBusy"/> property.</summary>
    public static readonly DependencyProperty IsBusyProperty = Register<bool>(nameof(IsBusy), defaultValue: false);

    /// <summary>Identifies the <see cref="Progress"/> property.</summary>
    public static readonly DependencyProperty ProgressProperty = Register<double>(nameof(Progress), defaultValue: 0.0);

    /// <summary>Gets or sets how serious the issue is, which the icon shows.</summary>
    public FindingSeverity Severity { get => (FindingSeverity)this.GetValue(SeverityProperty); set => this.SetValue(SeverityProperty, value); }

    /// <summary>Gets or sets what is wrong, as a sentence; it wraps and is never cut off.</summary>
    public string Message { get => (string)this.GetValue(MessageProperty); set => this.SetValue(MessageProperty, value); }

    /// <summary>Gets or sets where it is and what it means, under the message; empty to show the message alone.</summary>
    public string Caption { get => (string)this.GetValue(CaptionProperty); set => this.SetValue(CaptionProperty, value); }

    /// <summary>Gets or sets a short count before the actions, such as <c>×3</c>; empty for none.</summary>
    public string Badge { get => (string)this.GetValue(BadgeProperty); set => this.SetValue(BadgeProperty, value); }

    /// <summary>Gets or sets what the user can do about it: an element, or data that <see cref="ActionsTemplateSelector"/>
    /// shows.</summary>
    public object? Actions { get => this.GetValue(ActionsProperty); set => this.SetValue(ActionsProperty, value); }

    /// <summary>Gets or sets what chooses the template of <see cref="Actions"/>.</summary>
    public DataTemplateSelector? ActionsTemplateSelector { get => (DataTemplateSelector?)this.GetValue(ActionsTemplateSelectorProperty); set => this.SetValue(ActionsTemplateSelectorProperty, value); }

    /// <summary>Gets or sets what the row shows under itself when it is expanded; null for a row that does not expand.</summary>
    public object? Details { get => this.GetValue(DetailsProperty); set => this.SetValue(DetailsProperty, value); }

    /// <summary>Gets or sets what chooses the template of <see cref="Details"/>.</summary>
    public DataTemplateSelector? DetailsTemplateSelector { get => (DataTemplateSelector?)this.GetValue(DetailsTemplateSelectorProperty); set => this.SetValue(DetailsTemplateSelectorProperty, value); }

    /// <summary>Gets or sets a value indicating whether the details show.</summary>
    public bool IsExpanded { get => (bool)this.GetValue(IsExpandedProperty); set => this.SetValue(IsExpandedProperty, value); }

    /// <summary>Gets or sets a value indicating whether a row that does not expand keeps the place of the arrow, so that the
    /// actions of a list line up.</summary>
    public bool ReservesExpander { get => (bool)this.GetValue(ReservesExpanderProperty); set => this.SetValue(ReservesExpanderProperty, value); }

    /// <summary>Gets or sets a value indicating whether the issue is being fixed: the row shows <see cref="Progress"/> in
    /// place of its actions and details.</summary>
    public bool IsBusy { get => (bool)this.GetValue(IsBusyProperty); set => this.SetValue(IsBusyProperty, value); }

    /// <summary>Gets or sets how much is done while the row is busy, from 0 to 1.</summary>
    public double Progress { get => (double)this.GetValue(ProgressProperty); set => this.SetValue(ProgressProperty, value); }

    private static DependencyProperty Register<T>(string name, object? defaultValue)
        => DependencyProperty.Register(name, typeof(T), typeof(IssueRow), new PropertyMetadata(defaultValue, static (sender, _) => ((IssueRow)sender).Update(useTransitions: true)));
}
