// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using System.Runtime.InteropServices;
using DroidNet.Aura.Decoration;
using Microsoft.UI;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using WinRT.Interop;

namespace DroidNet.Aura.Windowing;

/// <content>
///     Ownership. A window can belong to another one: it stays above its owner, is hidden and closed with it, and has no
///     place in the taskbar. This part ties the two together and knows which windows a window owns.
/// </content>
public sealed partial class WindowManagerService
{
    /// <inheritdoc />
    public async Task<IManagedWindow> RegisterOwnedWindowAsync(
        Window window,
        WindowCategory category,
        WindowId owner,
        IReadOnlyDictionary<string, object>? metadata = null)
        => await this.RegisterAsync(window, category, owner, metadata).ConfigureAwait(false);

    // Without a button in the taskbar, a minimized window would be a stub in the corner of the screen.
    private static WindowDecorationOptions? WithoutMinimize(WindowDecorationOptions? decoration)
        => decoration is null ? null : decoration with { Buttons = decoration.Buttons with { ShowMinimize = false } };

    // Windows keeps an owned window above its owner, and hides it while the owner is minimized.
    private static void AttachToOwner(Window window, ManagedWindow owner)
    {
        const int GWLP_HWNDPARENT = -8;
        var previous = SetWindowLongPtr(WindowNative.GetWindowHandle(window), GWLP_HWNDPARENT, WindowNative.GetWindowHandle(owner.Window));
        if (previous == 0 && Marshal.GetLastPInvokeError() is var error and not 0)
        {
            throw new Win32Exception(error);
        }

        window.AppWindow.IsShownInSwitchers = false;
        if (window.AppWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.IsMinimizable = false;
        }

        CenterOver(window.AppWindow, owner);
    }

    private static void CenterOver(AppWindow window, ManagedWindow owner)
        => window.MoveAndResize(BoundsOver(owner, window.Size.Width, window.Size.Height));

    private static Windows.Graphics.RectInt32 BoundsOver(ManagedWindow owner, int width, int height)
    {
        // A minimized window is far outside of every display.
        var over = owner.IsMinimized() ? owner.RestoredBounds : owner.CurrentBounds;
        var centerX = over.X + (over.Width / 2);
        var centerY = over.Y + (over.Height / 2);
        var bounds = new Windows.Graphics.RectInt32(
            centerX - (width / 2),
            centerY - (height / 2),
            width,
            height);
        return ClampToWorkArea(bounds, GetMonitorInfoForPoint(centerX, centerY).rcWork);
    }

    // The windows that a window owns, directly or through another one, each before its owner.
    private List<ManagedWindow> WindowsOwnedBy(WindowId owner)
    {
        List<ManagedWindow> owned = [];
        foreach (var window in this.windows.Values.Where(window => window.Owner == owner))
        {
            owned.AddRange(this.WindowsOwnedBy(window.Id));
            owned.Add(window);
        }

        return owned;
    }
}
