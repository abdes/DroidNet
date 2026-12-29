// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using System.Globalization;
using DroidNet.Aura;
using DroidNet.Aura.Windowing;
using Microsoft.UI;

namespace DroidNet.Samples.Aura.MultiWindow;

/// <summary>
///     Opens the sample's tool windows. A tool that refuses to close keeps its owner open too, and the next tool opens
///     where the last one was closed.
/// </summary>
[SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "The sample's view models take it")]
public sealed class DemoToolWindows : IDisposable
{
    private readonly IWindowFactory factory;
    private readonly IWindowManagerService windows;

    private string? lastPlacement;
    private int count;

    /// <summary>
    ///     Initializes a new instance of the <see cref="DemoToolWindows"/> class.
    /// </summary>
    /// <param name="factory">Creates the windows.</param>
    /// <param name="windows">The window manager, which asks before a window closes.</param>
    public DemoToolWindows(IWindowFactory factory, IWindowManagerService windows)
    {
        ArgumentNullException.ThrowIfNull(windows);
        this.factory = factory;
        this.windows = windows;
        windows.WindowClosing += this.OnWindowClosingAsync;
    }

    /// <summary>Opens a tool window that belongs to another window.</summary>
    /// <param name="ownerId">The window it belongs to.</param>
    /// <returns>A task that completes when the window is open.</returns>
    public async Task OpenAsync(WindowId ownerId)
    {
        if (this.windows.GetWindow(ownerId) is not { } owner)
        {
            return;
        }

        var window = await this.factory.CreateOwnedWindow<ToolWindow>(WindowCategory.Tool, ownerId).ConfigureAwait(true);
        var id = window.AppWindow.Id;
        window.Title = string.Create(CultureInfo.InvariantCulture, $"Tool {++this.count}");
        window.View = new ToolView { ViewModel = new ToolViewModel(this, id, owner) };

        // A tool of a tool opens over it, and the others where the last one was.
        if (owner.Owner is null && this.lastPlacement is { } placement)
        {
            await this.windows.RestoreWindowPlacementAsync(id, placement).ConfigureAwait(true);
        }

        window.Activate();
    }

    /// <inheritdoc/>
    public void Dispose() => this.windows.WindowClosing -= this.OnWindowClosingAsync;

    private Task OnWindowClosingAsync(object? sender, WindowClosingEventArgs args)
    {
        if (this.windows.GetWindow(args.WindowId)?.Window is ToolWindow { View: ToolView { ViewModel: { } tool } })
        {
            args.Cancel |= tool.RefusesToClose;
            this.lastPlacement = this.windows.GetWindowPlacementString(args.WindowId);
        }

        return Task.CompletedTask;
    }
}
