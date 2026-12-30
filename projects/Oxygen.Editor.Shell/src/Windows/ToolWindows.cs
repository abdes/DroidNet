// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura;
using DroidNet.Aura.Windowing;
using DroidNet.Hosting.WinUI;
using Microsoft.UI;
using Microsoft.UI.Xaml;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>The tool windows of a project session, over Aura's. A new one opens where the last of its kind was closed.</summary>
public sealed class ToolWindows : IToolWindows, IWindowCloseParticipant, IDisposable
{
    private readonly IWindowFactory factory;
    private readonly IWindowManagerService windows;
    private readonly ToolWindowPlacements placements;
    private readonly HostingContext hosting;
    private readonly IDisposable membership;

    // The windows that are open or opening: somebody may ask again before the first one shows.
    private readonly Dictionary<(WindowId Owner, string Kind), Task<Opened>> opened = [];

    /// <summary>Initializes a new instance of the <see cref="ToolWindows"/> class.</summary>
    /// <param name="factory">Creates the windows.</param>
    /// <param name="windows">The window manager, which knows the windows and where they are.</param>
    /// <param name="closes">The close of the editor's windows, which this takes part in.</param>
    /// <param name="placements">Where the windows were.</param>
    /// <param name="hosting">The UI thread, where a window is asked for its place.</param>
    public ToolWindows(IWindowFactory factory, IWindowManagerService windows, ICloseAndExit closes, ToolWindowPlacements placements, HostingContext hosting)
    {
        ArgumentNullException.ThrowIfNull(windows);
        ArgumentNullException.ThrowIfNull(closes);
        this.factory = factory;
        this.windows = windows;
        this.placements = placements;
        this.hosting = hosting;
        this.membership = closes.Join(this);
        windows.WindowClosed += this.OnWindowClosedAsync;
    }

    /// <inheritdoc/>
    public WindowCloseLevel Level => WindowCloseLevel.Window;

    /// <inheritdoc/>
    public async Task<TView?> ShowAsync<TView>(ToolWindowKind kind, WindowId owner, Func<TView> createView)
        where TView : UIElement
    {
        ArgumentNullException.ThrowIfNull(kind);
        ArgumentNullException.ThrowIfNull(createView);
        if (this.windows.GetWindow(owner) is null)
        {
            return null;
        }

        var key = (owner, kind.Id);
        if (!this.opened.TryGetValue(key, out var opening))
        {
            opening = this.OpenAsync(kind, owner, createView);
            this.opened[key] = opening;
        }

        try
        {
            var tool = await opening.ConfigureAwait(true);
            tool.Window.Activate();
            return (TView)tool.View;
        }
        catch
        {
            _ = this.opened.Remove(key);
            throw;
        }
    }

    /// <inheritdoc/>
    public Task<WindowCloseStep?> PrepareAsync(WindowClose close)
    {
        ArgumentNullException.ThrowIfNull(close);
        return Task.FromResult<WindowCloseStep?>(new WindowCloseStep(
            finalize: () => this.hosting.Dispatcher.DispatchAsync(() => this.KeepPlacementAsync(close.Window))));
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.windows.WindowClosed -= this.OnWindowClosedAsync;
        this.membership.Dispose();

        // The session ends before its last window is gone, and the views use what the session has.
        foreach (var tool in this.OpenWindows())
        {
            tool.Release();
        }

        this.opened.Clear();
    }

    private async Task<Opened> OpenAsync(ToolWindowKind kind, WindowId owner, Func<UIElement> createView)
    {
        var placement = await this.placements.LoadAsync(kind).ConfigureAwait(true);
        var window = await this.factory.CreateOwnedWindow<ToolWindow>(WindowCategory.Tool, owner).ConfigureAwait(true);
        var view = createView();
        window.Title = kind.Title;
        window.View = view;
        window.SetSize(kind.Size, kind.MinimumSize);
        if (placement is not null)
        {
            await this.windows.RestoreWindowPlacementAsync(window.AppWindow.Id, placement).ConfigureAwait(true);
        }

        return new Opened(kind, owner, window, window.AppWindow.Id, view);
    }

    private IEnumerable<Opened> OpenWindows()
        => this.opened.Values.Where(static opening => opening.IsCompletedSuccessfully).Select(static opening => opening.Result);

    private Opened? Find(WindowId id) => this.OpenWindows().FirstOrDefault(tool => tool.Id == id);

    private Task KeepPlacementAsync(WindowId closing)
        => this.Find(closing) is { } tool && this.windows.GetWindowPlacementString(closing) is { } placement
            ? this.placements.SaveAsync(tool.Kind, placement)
            : Task.CompletedTask;

    private Task OnWindowClosedAsync(object? sender, WindowClosedEventArgs args)
    {
        if (this.Find(args.WindowId) is { } tool)
        {
            _ = this.opened.Remove((tool.Owner, tool.Kind.Id));
            tool.Release();
        }

        return Task.CompletedTask;
    }

    private sealed record Opened(ToolWindowKind Kind, WindowId Owner, ToolWindow Window, WindowId Id, UIElement View)
    {
        public void Release() => (this.View as IDisposable)?.Dispose();
    }
}
