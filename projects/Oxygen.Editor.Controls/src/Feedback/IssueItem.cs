// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace Oxygen.Editor.Controls;

/// <summary>
///     One item in the details of an <see cref="IssueRow"/>, in line with its header: what it is, where it is, content of
///     its own under them, what the user can do about it alone, and a menu of what else there is to do.
/// </summary>
[TemplatePart(Name = MessagePartName, Type = typeof(FrameworkElement))]
[TemplatePart(Name = CaptionPartName, Type = typeof(FrameworkElement))]
[TemplatePart(Name = MorePartName, Type = typeof(Button))]
public sealed partial class IssueItem : ContentControl
{
    /// <summary>Identifies the <see cref="Message"/> property.</summary>
    public static readonly DependencyProperty MessageProperty = Register<string>(nameof(Message), string.Empty);

    /// <summary>Identifies the <see cref="Caption"/> property.</summary>
    public static readonly DependencyProperty CaptionProperty = Register<string>(nameof(Caption), string.Empty);

    /// <summary>Identifies the <see cref="Actions"/> property.</summary>
    public static readonly DependencyProperty ActionsProperty = Register<object>(nameof(Actions), defaultValue: null);

    /// <summary>Identifies the <see cref="More"/> property.</summary>
    public static readonly DependencyProperty MoreProperty = Register<FlyoutBase>(nameof(More), defaultValue: null);

    private const string MessagePartName = "PART_Message";
    private const string CaptionPartName = "PART_Caption";
    private const string MorePartName = "PART_More";

    private FrameworkElement? message;
    private FrameworkElement? caption;
    private Button? more;

    /// <summary>Initializes a new instance of the <see cref="IssueItem"/> class.</summary>
    public IssueItem()
    {
        this.DefaultStyleKey = typeof(IssueItem);
    }

    /// <summary>Gets or sets what the item is; empty when its content says it.</summary>
    public string Message { get => (string)this.GetValue(MessageProperty); set => this.SetValue(MessageProperty, value); }

    /// <summary>Gets or sets where it is or what is wrong with it; empty for nothing.</summary>
    public string Caption { get => (string)this.GetValue(CaptionProperty); set => this.SetValue(CaptionProperty, value); }

    /// <summary>Gets or sets what the user can do about this item alone.</summary>
    public object? Actions { get => this.GetValue(ActionsProperty); set => this.SetValue(ActionsProperty, value); }

    /// <summary>Gets or sets the menu of what else there is to do with the item; null for none.</summary>
    public FlyoutBase? More { get => (FlyoutBase?)this.GetValue(MoreProperty); set => this.SetValue(MoreProperty, value); }

    /// <inheritdoc />
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();
        this.message = this.GetTemplateChild(MessagePartName) as FrameworkElement;
        this.caption = this.GetTemplateChild(CaptionPartName) as FrameworkElement;
        this.more = this.GetTemplateChild(MorePartName) as Button;
        this.Update();
    }

    private static DependencyProperty Register<T>(string name, object? defaultValue)
        => DependencyProperty.Register(name, typeof(T), typeof(IssueItem), new PropertyMetadata(defaultValue, static (sender, _) => ((IssueItem)sender).Update()));

    private void Update()
    {
        this.message?.Visibility = string.IsNullOrWhiteSpace(this.Message) ? Visibility.Collapsed : Visibility.Visible;
        this.caption?.Visibility = string.IsNullOrWhiteSpace(this.Caption) ? Visibility.Collapsed : Visibility.Visible;
        this.more?.Visibility = this.More is null ? Visibility.Collapsed : Visibility.Visible;
        this.more?.Flyout = this.More;
    }
}
