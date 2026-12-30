// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Runtime.CompilerServices;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;
using Windows.UI;
using Windows.UI.ViewManagement;
using CompositionColorBrush = Windows.UI.Composition.CompositionColorBrush;
using Compositor = Windows.UI.Composition.Compositor;

namespace DroidNet.Aura.Decoration;

/// <summary>
///     Fills a window with the solid background color of its theme, whether the window is in use or not.
/// </summary>
/// <remarks>
///     A window without any backdrop is black where its content is transparent, also in the light theme. The color is the
///     one that Mica falls back to, so windows with either of them go together.
/// </remarks>
internal sealed partial class SolidBackdrop : SystemBackdrop
{
    // SolidBackgroundFillColorBase of WinUI, for a theme that is not that of the application.
    private static readonly Color Dark = Color.FromArgb(255, 32, 32, 32);
    private static readonly Color Light = Color.FromArgb(255, 243, 243, 243);

    private readonly ConditionalWeakTable<ICompositionSupportsSystemBackdrop, CompositionColorBrush> brushes = [];

    /// <inheritdoc/>
    protected override void OnTargetConnected(ICompositionSupportsSystemBackdrop connectedTarget, XamlRoot xamlRoot)
    {
        base.OnTargetConnected(connectedTarget, xamlRoot);

        // The compositor of Windows, which draws backdrops, needs a dispatcher queue of Windows on this thread.
        Microsoft.UI.Dispatching.DispatcherQueue.GetForCurrentThread().EnsureSystemDispatcherQueue();
        var brush = new Compositor().CreateColorBrush(this.ColorFor(connectedTarget, xamlRoot));
        this.brushes.AddOrUpdate(connectedTarget, brush);
        connectedTarget.SystemBackdrop = brush;
    }

    /// <inheritdoc/>
    protected override void OnTargetDisconnected(ICompositionSupportsSystemBackdrop disconnectedTarget)
    {
        base.OnTargetDisconnected(disconnectedTarget);
        disconnectedTarget.SystemBackdrop = null;
        _ = this.brushes.Remove(disconnectedTarget);
    }

    /// <inheritdoc/>
    protected override void OnDefaultSystemBackdropConfigurationChanged(ICompositionSupportsSystemBackdrop target, XamlRoot xamlRoot)
    {
        // WinUI does not always say which target it means, and its own implementation refuses that. A window has one backdrop, so
        // all of its targets are meant.
        foreach (var (connected, brush) in this.brushes)
        {
            brush.Color = this.ColorFor(connected, xamlRoot);
        }
    }

    private Color ColorFor(ICompositionSupportsSystemBackdrop target, XamlRoot xamlRoot)
    {
        var configuration = this.GetDefaultSystemBackdropConfiguration(target, xamlRoot);
        return configuration.IsHighContrast
            ? new UISettings().GetColorValue(UIColorType.Background)
            : configuration.Theme == SystemBackdropTheme.Light ? Light : Dark;
    }
}
