// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using System.Runtime.InteropServices;
using System.Text.Json;
using CommunityToolkit.WinUI;
using Microsoft.UI;
using Microsoft.UI.Windowing;

namespace DroidNet.Aura.Windowing;

/// <content>
///     Placement. This part describes where a window is as text that an application can keep, and puts a window back there,
///     on a display that people can see.
/// </content>
/// <remarks>
///     When Aura records your window layout, it looks at the window’s last “normal” size and
///     position (even if you currently have it minimized or maximized). It figures out which
///     monitor that rectangle belongs to so it can keep the right work area in mind, then notes
///     whether you left the window restored, maximized, minimized, or in full screen. All of that
///     gets written into a small JSON blob whenever the window manager asks for placement data, so
///     whatever persistence store you use (settings, profile sync, etc.) can remember both the
///     geometry and the presenter state.
///     <para>
///     When Aura restores a window, it reads that blob back in. It first verifies the saved bounds,
///     clamps or centers them so they stay on-screen relative to the monitor that was active
///     before, and applies those bounds as the new “restore” rectangle. Only after the bounds are
///     locked in does Aura reapply the presenter: full screen if that’s what you used last time,
///     otherwise maximized, minimized, or simply restored. The result is that your windows come
///     back exactly how you left them, without flashing through the wrong size or losing their
///     preferred position.
///     </para><para>
///     NOTE: The actual persistence mechanism (where you store the JSON blob) is up to you. This
///     class just provides the means to serialize and deserialize/apply the placement data.
///     </para>
/// </remarks>
public sealed partial class WindowManagerService
{
    private enum WindowPlacementPresenterState
    {
        Restored,
        Maximized,
        Minimized,
        FullScreen,
    }

    /// <inheritdoc />
    public string? GetWindowPlacementString(WindowId windowId)
    {
        if (!this.windows.TryGetValue(windowId, out var window))
        {
            return null;
        }

        var bounds = window.RestoredBounds;
        var presenterState = GetPersistedPresenterState(window);

        // Use the window center to resolve the monitor work area
        var centerX = bounds.X + (bounds.Width / 2);
        var centerY = bounds.Y + (bounds.Height / 2);

        var hMon = MonitorFromPoint(new POINT(centerX, centerY), MonitorDefaultToNearest);
        var mi = default(MONITORINFO);
        mi.cbSize = (uint)Marshal.SizeOf<MONITORINFO>();
        if (!GetMonitorInfo(hMon, ref mi))
        {
            // Fallback to primary monitor
            hMon = MonitorFromPoint(new POINT(0, 0), MonitorDefaultToPrimary);
            mi = default;
            mi.cbSize = (uint)Marshal.SizeOf<MONITORINFO>();
            _ = GetMonitorInfo(hMon, ref mi);
        }

        var placement = new
        {
            Bounds = new { bounds.X, bounds.Y, bounds.Width, bounds.Height },
            MonitorWorkArea = new { mi.rcWork.Left, mi.rcWork.Top, mi.rcWork.Right, mi.rcWork.Bottom },
            PresenterState = presenterState.ToString(),
            SavedAt = DateTimeOffset.UtcNow,
        };

        return JsonSerializer.Serialize(placement);
    }

    /// <inheritdoc />
    public async Task RestoreWindowPlacementAsync(WindowId windowId, string placement)
    {
        if (string.IsNullOrWhiteSpace(placement))
        {
            return;
        }

        if (!this.windows.TryGetValue(windowId, out var window))
        {
            return;
        }

        try
        {
            using var doc = JsonDocument.Parse(placement);
            var root = doc.RootElement;

            if (!TryGetSavedBounds(root, out var saved))
            {
                return;
            }

            var presenterState = TryGetPresenterState(root, out var parsedState)
                ? parsedState
                : WindowPlacementPresenterState.Restored;

            // A window that is in its place already was seen there.
            if (presenterState is WindowPlacementPresenterState.Restored && await IsRestoredAsync(window, saved).ConfigureAwait(true))
            {
                return;
            }

            var finalRect = this.FindBounds(window, saved);
            window.RestoredBounds = finalRect;
            await this.SetWindowBoundsAsync(windowId, finalRect).ConfigureAwait(false);
            await ApplyPresenterStateAsync(window, presenterState).ConfigureAwait(false);

            // The display takes long to say whether it is on, and nobody waits for that.
            _ = this.LeaveDarkDisplayAsync(window, finalRect, presenterState);
        }
        catch (JsonException)
        {
            // Ignore invalid placement strings
        }
    }

    private static Windows.Graphics.RectInt32 CenteredIn(RECT work, int width, int height)
    {
        width = Math.Min(width, work.Width);
        height = Math.Min(height, work.Height);
        return new Windows.Graphics.RectInt32
        {
            X = work.Left + ((work.Width - width) / 2),
            Y = work.Top + ((work.Height - height) / 2),
            Width = width,
            Height = height,
        };
    }

    private static bool TryGetSavedBounds(JsonElement root, out Windows.Graphics.RectInt32 saved)
    {
        saved = default;
        if (!root.TryGetProperty("Bounds", out var boundsEl))
        {
            return false;
        }

        try
        {
            saved = new Windows.Graphics.RectInt32
            {
                X = boundsEl.GetProperty("X").GetInt32(),
                Y = boundsEl.GetProperty("Y").GetInt32(),
                Width = boundsEl.GetProperty("Width").GetInt32(),
                Height = boundsEl.GetProperty("Height").GetInt32(),
            };

            return true;
        }
        catch (JsonException)
        {
            return false;
        }
    }

    private static MONITORINFO GetMonitorInfoForPoint(int centerX, int centerY)
    {
        var hMon = MonitorFromPoint(new POINT(centerX, centerY), MonitorDefaultToNearest);
        var mi = default(MONITORINFO);
        mi.cbSize = (uint)Marshal.SizeOf<MONITORINFO>();
        if (!GetMonitorInfo(hMon, ref mi))
        {
            hMon = MonitorFromPoint(new POINT(0, 0), MonitorDefaultToPrimary);
            mi = default;
            mi.cbSize = (uint)Marshal.SizeOf<MONITORINFO>();
            _ = GetMonitorInfo(hMon, ref mi);
        }

        return mi;
    }

    // Returns nothing when the display is on, when it does not say, and when no other one is on. Then nothing is better than it.
    private static async Task<RECT?> FindDisplayInsteadAsync(nint display)
    {
        // The primary display comes first.
        var areas = DisplayArea.FindAll();
        var others = new List<nint>();
        for (var index = 0; index < areas.Count; index++)
        {
            var monitor = Win32Interop.GetMonitorFromDisplayId(areas[index].DisplayId);
            if (monitor != display)
            {
                others.Insert(areas[index].IsPrimary ? 0 : others.Count, monitor);
            }
        }

        if (others.Count == 0)
        {
            return null;
        }

        var instead = await Task.Run(() => DisplayPower.IsOff(display) ? others.Find(other => !DisplayPower.IsOff(other)) : 0).ConfigureAwait(false);
        var info = default(MONITORINFO);
        info.cbSize = (uint)Marshal.SizeOf<MONITORINFO>();
        return instead != 0 && GetMonitorInfo(instead, ref info) ? info.rcWork : null;
    }

    private static bool TryGetPresenterState(JsonElement root, out WindowPlacementPresenterState state)
    {
        state = WindowPlacementPresenterState.Restored;
        if (!root.TryGetProperty("PresenterState", out var stateElement) || stateElement.ValueKind != JsonValueKind.String)
        {
            return false;
        }

        var value = stateElement.GetString();
        return !string.IsNullOrWhiteSpace(value) && Enum.TryParse(value, ignoreCase: true, out state);
    }

    private static WindowPlacementPresenterState GetPersistedPresenterState(ManagedWindow window)
        => window.IsFullScreen()
            ? WindowPlacementPresenterState.FullScreen
            : window.IsMinimized()
                ? WindowPlacementPresenterState.Minimized
                : window.IsMaximized()
                    ? WindowPlacementPresenterState.Maximized
                    : WindowPlacementPresenterState.Restored;

    private static async Task ApplyPresenterStateAsync(ManagedWindow window, WindowPlacementPresenterState presenterState)
    {
        switch (presenterState)
        {
            case WindowPlacementPresenterState.FullScreen:
                await SetFullScreenPresenterAsync(window).ConfigureAwait(false);
                break;
            case WindowPlacementPresenterState.Maximized:
                await window.MaximizeAsync().ConfigureAwait(false);
                break;
            case WindowPlacementPresenterState.Minimized:
                await window.MinimizeAsync().ConfigureAwait(false);
                break;
            default:
                // Windows shows and activates a window that is restored, and its place is no reason for that.
                if (!await IsRestoredAsync(window).ConfigureAwait(false))
                {
                    await window.RestoreAsync().ConfigureAwait(false);
                }

                break;
        }
    }

    // Whether a window is neither minimized nor maximized, and is at a place when one is given.
    private static Task<bool> IsRestoredAsync(ManagedWindow window, Windows.Graphics.RectInt32? place = null)
        => window.DispatcherQueue.EnqueueAsync(
            () => window.Window.AppWindow.Presenter is OverlappedPresenter { State: OverlappedPresenterState.Restored }
                && (place is null || window.CurrentBounds == place));

    private static async Task SetFullScreenPresenterAsync(ManagedWindow window)
        => await window.DispatcherQueue.EnqueueAsync(() =>
        {
            var appWindow = window.Window.AppWindow;
            try
            {
                appWindow.SetPresenter(AppWindowPresenterKind.FullScreen);
            }
            catch (Exception ex) when (ex is NotSupportedException or ArgumentException)
            {
                if (appWindow.Presenter is OverlappedPresenter presenter)
                {
                    presenter.Maximize();
                }
            }
        }).ConfigureAwait(false);

    // The display that has the middle of a place.
    private static nint DisplayOf(Windows.Graphics.RectInt32 place)
        => MonitorFromPoint(new POINT(place.X + (place.Width / 2), place.Y + (place.Height / 2)), MonitorDefaultToNearest);

    private Windows.Graphics.RectInt32 FindBounds(ManagedWindow window, Windows.Graphics.RectInt32 saved)
    {
        var work = GetMonitorInfoForPoint(saved.X + (saved.Width / 2), saved.Y + (saved.Height / 2)).rcWork;
        if (RectsIntersect(saved.X, saved.Y, saved.Width, saved.Height, work.Left, work.Top, work.Width, work.Height))
        {
            return ClampToWorkArea(saved, work);
        }

        // The place is gone, and a window that belongs to another one is looked for there.
        return this.FindOwner(window) is { } owner ? BoundsOver(owner, saved.Width, saved.Height) : CenteredIn(work, saved.Width, saved.Height);
    }

    private ManagedWindow? FindOwner(ManagedWindow window)
        => window.Owner is { } id && this.windows.TryGetValue(id, out var owner) ? owner : null;

    // Moves a window that was put on a display that says that it is switched off to one that is on. Nobody saw it before.
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Nobody awaits it, and the window stays where it was put.")]
    private async Task LeaveDarkDisplayAsync(ManagedWindow window, Windows.Graphics.RectInt32 place, WindowPlacementPresenterState presenterState)
    {
        try
        {
            var dark = DisplayOf(place);
            if (await FindDisplayInsteadAsync(dark).ConfigureAwait(false) is not { } work)
            {
                return;
            }

            var isMoved = await window.DispatcherQueue.EnqueueAsync(() => this.TryMoveAway(window, place, dark, work)).ConfigureAwait(false);
            if (isMoved)
            {
                await ApplyPresenterStateAsync(window, presenterState).ConfigureAwait(false);
            }
        }
        catch (Exception exception)
        {
            this.LogDarkDisplayNotLeft(window.Id, exception);
        }
    }

    // It stays when it has closed meanwhile, or when somebody has moved it.
    private bool TryMoveAway(ManagedWindow window, Windows.Graphics.RectInt32 place, nint dark, RECT work)
    {
        if (!this.windows.ContainsKey(window.Id) || window.RestoredBounds.X != place.X || window.RestoredBounds.Y != place.Y)
        {
            return false;
        }

        var appWindow = window.Window.AppWindow;
        if (appWindow.Presenter is not OverlappedPresenter)
        {
            appWindow.SetPresenter(AppWindowPresenterKind.Overlapped);
        }

        if (appWindow.Presenter is OverlappedPresenter { State: not OverlappedPresenterState.Restored } presenter)
        {
            presenter.Restore(activateWindow: false);
        }

        // The owner can be on the same display, and leaves it by itself.
        var instead = this.FindOwner(window) is { } owner && DisplayOf(owner.CurrentBounds) != dark
            ? BoundsOver(owner, place.Width, place.Height)
            : CenteredIn(work, place.Width, place.Height);
        window.RestoredBounds = instead;
        appWindow.MoveAndResize(instead);
        return true;
    }
}
