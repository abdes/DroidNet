// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Windows.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace DroidNet.Controls;

/// <content>Defines what the banner shows, its action and the menu of the others.</content>
public sealed partial class Banner
{
    /// <summary>
    ///     Identifies the <see cref="Title"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty TitleProperty = DependencyProperty.Register(
        nameof(Title),
        typeof(string),
        typeof(Banner),
        new PropertyMetadata(string.Empty));

    /// <summary>
    ///     Identifies the <see cref="Message"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty MessageProperty = DependencyProperty.Register(
        nameof(Message),
        typeof(string),
        typeof(Banner),
        new PropertyMetadata(string.Empty));

    /// <summary>
    ///     Identifies the <see cref="Severity"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty SeverityProperty = DependencyProperty.Register(
        nameof(Severity),
        typeof(InfoBarSeverity),
        typeof(Banner),
        new PropertyMetadata(InfoBarSeverity.Informational, static (sender, _) => ((Banner)sender).UpdateSeverityVisualState()));

    /// <summary>
    ///     Identifies the <see cref="ActionLabel"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty ActionLabelProperty = DependencyProperty.Register(
        nameof(ActionLabel),
        typeof(string),
        typeof(Banner),
        new PropertyMetadata(string.Empty, static (sender, _) => ((Banner)sender).UpdateActions()));

    /// <summary>
    ///     Identifies the <see cref="ActionCommand"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty ActionCommandProperty = DependencyProperty.Register(
        nameof(ActionCommand),
        typeof(ICommand),
        typeof(Banner),
        new PropertyMetadata(defaultValue: null));

    /// <summary>
    ///     Identifies the <see cref="More"/> dependency property.
    /// </summary>
    public static readonly DependencyProperty MoreProperty = DependencyProperty.Register(
        nameof(More),
        typeof(FlyoutBase),
        typeof(Banner),
        new PropertyMetadata(defaultValue: null, static (sender, _) => ((Banner)sender).UpdateActions()));

    /// <summary>
    ///     Gets or sets what has happened, in a few words.
    /// </summary>
    public string Title
    {
        get => (string)this.GetValue(TitleProperty);
        set => this.SetValue(TitleProperty, value);
    }

    /// <summary>
    ///     Gets or sets one sentence about it. It wraps, and is never cut off.
    /// </summary>
    public string Message
    {
        get => (string)this.GetValue(MessageProperty);
        set => this.SetValue(MessageProperty, value);
    }

    /// <summary>
    ///     Gets or sets how serious it is, which the icon and the background show.
    /// </summary>
    public InfoBarSeverity Severity
    {
        get => (InfoBarSeverity)this.GetValue(SeverityProperty);
        set => this.SetValue(SeverityProperty, value);
    }

    /// <summary>
    ///     Gets or sets the text of the button, which names the recommended next action; empty for no button.
    /// </summary>
    public string ActionLabel
    {
        get => (string)this.GetValue(ActionLabelProperty);
        set => this.SetValue(ActionLabelProperty, value);
    }

    /// <summary>
    ///     Gets or sets what the button does.
    /// </summary>
    public ICommand? ActionCommand
    {
        get => (ICommand?)this.GetValue(ActionCommandProperty);
        set => this.SetValue(ActionCommandProperty, value);
    }

    /// <summary>
    ///     Gets or sets the menu of what else can be done; <see langword="null"/>, or a menu without items, for nothing.
    /// </summary>
    public FlyoutBase? More
    {
        get => (FlyoutBase?)this.GetValue(MoreProperty);
        set => this.SetValue(MoreProperty, value);
    }
}
