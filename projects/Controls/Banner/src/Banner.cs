// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Windows.UI.ViewManagement;

namespace DroidNet.Controls;

/// <summary>
///     Tells the user something they should know now, and offers the best next step. It has the look of the WinUI
///     <see cref="InfoBar"/>.
/// </summary>
/// <remarks>
///     <para>
///     A banner has at most one button: the recommended next action. Whatever else can be done is in <see cref="More"/>, a
///     menu behind the three dots at its end. Without an action there is no button, and without other actions there are no
///     dots.
///     </para>
///     <para>
///     A banner cannot be closed. It shows while what it tells is true: bind its <see cref="UIElement.Visibility"/> to that.
///     A screen reader announces it when it appears.
///     </para>
/// </remarks>
/// <example>
/// <![CDATA[
/// <controls:Banner
///     Title="File changed on disk"
///     Message="{x:Bind ViewModel.Notice, Mode=OneWay}"
///     ActionCommand="{x:Bind ViewModel.ReloadCommand}"
///     ActionLabel="Reload"
///     Severity="Warning"
///     Visibility="{x:Bind ViewModel.IsChangedOnDisk, Mode=OneWay}">
///     <controls:Banner.More>
///         <MenuFlyout>
///             <MenuFlyoutItem Command="{x:Bind ViewModel.KeepMineCommand}" Text="Keep mine" />
///         </MenuFlyout>
///     </controls:Banner.More>
/// </controls:Banner>
/// ]]>
/// </example>
[TemplatePart(Name = ActionPartName, Type = typeof(Button))]
[TemplatePart(Name = MorePartName, Type = typeof(Button))]
[TemplateVisualState(GroupName = SeverityVisualStates, Name = InformationalVisualState)]
[TemplateVisualState(GroupName = SeverityVisualStates, Name = SuccessVisualState)]
[TemplateVisualState(GroupName = SeverityVisualStates, Name = WarningVisualState)]
[TemplateVisualState(GroupName = SeverityVisualStates, Name = ErrorVisualState)]
public sealed partial class Banner : Control
{
    private const string ActionPartName = "PartAction";
    private const string MorePartName = "PartMore";

    private const string SeverityVisualStates = "SeverityStates";
    private const string InformationalVisualState = "Informational";
    private const string SuccessVisualState = "Success";
    private const string WarningVisualState = "Warning";
    private const string ErrorVisualState = "Error";

    // From where the banner slides into its place.
    private const float AppearOffset = -16;

    private static readonly TimeSpan AppearDuration = TimeSpan.FromMilliseconds(250);

    private Button? action;
    private Button? more;

    /// <summary>
    ///     Initializes a new instance of the <see cref="Banner"/> class.
    /// </summary>
    public Banner()
    {
        this.DefaultStyleKey = typeof(Banner);
        this.AnimateAppearance();
        this.Loaded += (_, _) => this.Announce();
        _ = this.RegisterPropertyChangedCallback(VisibilityProperty, static (sender, _) => ((Banner)sender).Announce());
    }

    /// <inheritdoc />
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();
        this.action = this.GetTemplateChild(ActionPartName) as Button;
        this.more = this.GetTemplateChild(MorePartName) as Button;

        this.UpdateActions();
        this.UpdateSeverityVisualState();
    }

    /// <inheritdoc />
    protected override AutomationPeer OnCreateAutomationPeer() => new BannerAutomationPeer(this);

    // The composition layer runs this each time the banner is made visible.
    private void AnimateAppearance()
    {
        if (!new UISettings().AnimationsEnabled)
        {
            return;
        }

        ElementCompositionPreview.SetIsTranslationEnabled(this, value: true);
        var compositor = ElementCompositionPreview.GetElementVisual(this).Compositor;

        var fade = compositor.CreateScalarKeyFrameAnimation();
        fade.Target = nameof(Visual.Opacity);
        fade.Duration = AppearDuration;
        fade.InsertKeyFrame(0, 0);
        fade.InsertKeyFrame(1, 1);

        var slide = compositor.CreateScalarKeyFrameAnimation();
        slide.Target = "Translation.Y";
        slide.Duration = AppearDuration;
        slide.InsertKeyFrame(0, AppearOffset);
        slide.InsertKeyFrame(1, 0);

        var appear = compositor.CreateAnimationGroup();
        appear.Add(fade);
        appear.Add(slide);
        ElementCompositionPreview.SetImplicitShowAnimation(this, appear);
    }

    private void UpdateActions()
    {
        this.action?.Visibility = string.IsNullOrWhiteSpace(this.ActionLabel) ? Visibility.Collapsed : Visibility.Visible;
        this.more?.Visibility = this.More is null or MenuFlyout { Items.Count: 0 } ? Visibility.Collapsed : Visibility.Visible;
        this.more?.Flyout = this.More;
    }

    private void UpdateSeverityVisualState()
        => _ = VisualStateManager.GoToState(
            this,
            this.Severity switch
            {
                InfoBarSeverity.Success => SuccessVisualState,
                InfoBarSeverity.Warning => WarningVisualState,
                InfoBarSeverity.Error => ErrorVisualState,
                _ => InformationalVisualState,
            },
            useTransitions: false);

    // Later on the same thread: the title and the message may be set after the banner is made visible.
    private void Announce()
        => _ = this.DispatcherQueue.TryEnqueue(() =>
        {
            if (this.IsLoaded && this.Visibility == Visibility.Visible)
            {
                (FrameworkElementAutomationPeer.FromElement(this) as BannerAutomationPeer)?.Announce();
            }
        });
}
