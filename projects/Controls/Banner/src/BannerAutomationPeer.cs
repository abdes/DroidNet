// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml.Automation.Peers;

namespace DroidNet.Controls;

/// <summary>
///     Tells assistive technology what a <see cref="Banner"/> says, and announces it when it appears.
/// </summary>
/// <param name="owner">The banner.</param>
public sealed partial class BannerAutomationPeer(Banner owner) : FrameworkElementAutomationPeer(owner)
{
    private const string AppearedActivityId = "BannerAppeared";

    private Banner OwnerBanner => (Banner)this.Owner;

    /// <summary>
    ///     Announces the banner's title and message.
    /// </summary>
    internal void Announce()
        => this.RaiseNotificationEvent(
            AutomationNotificationKind.Other,
            AutomationNotificationProcessing.CurrentThenMostRecent,
            $"{this.OwnerBanner.Title}. {this.OwnerBanner.Message}",
            AppearedActivityId);

    /// <inheritdoc />
    protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.StatusBar;

    /// <inheritdoc />
    protected override string GetClassNameCore() => nameof(Banner);

    /// <inheritdoc />
    protected override string GetNameCore()
        => base.GetNameCore() is { Length: > 0 } name ? name : this.OwnerBanner.Title;
}
