// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Aura.Windowing;
using DroidNet.Coordinates;
using DroidNet.Docking;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Windows.Graphics;
using DockPanel = DroidNet.Docking.Controls.DockPanel;

namespace DroidNet.Aura.Docking;

/// <summary>
/// The place of docks in a window that Aura manages. Tabs are dragged as those of documents are, and a dock floats in a tool
/// window that belongs to the main one.
/// </summary>
public sealed partial class AuraDockingHost : IDockingHost
{
    private static readonly Size DefaultSize = new(400, 300);
    private static readonly Size MinimumSize = new(200, 120);

    // A window that has not moved for so long rests.
    private static readonly TimeSpan RestTime = TimeSpan.FromMilliseconds(300);

    private readonly DockingHostGroup group;
    private readonly AuraDockingHost? main;
    private readonly Action<UIElement> show;
    private readonly ILogger logger;

    // Only a floating host has a window of its own.
    private readonly ToolWindow? window;
    private readonly WindowId windowId;
    private readonly DispatcherQueueTimer? rest;
    private string? lastPlacement;
    private readonly bool activates = true;
    private bool isShown;
    private bool isClosing;

    /// <summary>
    /// Initializes a new instance of the <see cref="AuraDockingHost"/> class, which is a main host.
    /// </summary>
    /// <param name="group">What the hosts of one docker share.</param>
    /// <param name="show">Shows a content.</param>
    internal AuraDockingHost(DockingHostGroup group, Action<UIElement> show)
    {
        this.group = group;
        this.show = show;
        this.logger = group.LoggerFactory?.CreateLogger<AuraDockingHost>() ?? NullLogger<AuraDockingHost>.Instance;
    }

    private AuraDockingHost(AuraDockingHost main, ToolWindow window, bool activate)
        : this(main.group, content => window.View = content)
    {
        this.main = main;
        this.window = window;
        this.activates = activate;
        this.windowId = window.AppWindow.Id;
        this.group.Windows.WindowClosing += this.OnWindowClosingAsync;
        this.group.Windows.WindowClosed += this.OnWindowClosedAsync;

        this.rest = window.DispatcherQueue.CreateTimer();
        this.rest.Interval = RestTime;
        this.rest.IsRepeating = false;
        this.rest.Tick += this.OnRest;
        window.AppWindow.Changed += (_, args) =>
        {
            if ((args.DidPositionChange || args.DidSizeChange) && !this.isClosing)
            {
                // It starts anew with each step.
                this.rest.Start();
            }
        };
    }

    /// <inheritdoc/>
    public event EventHandler<DragEndedEventArgs>? DragEnded;

    /// <inheritdoc/>
    public event EventHandler? Closed;

    /// <inheritdoc/>
    public event EventHandler? PlacementChanged;

    /// <summary>
    /// Occurs on a main host when a panel cannot float because no window can be made. The panel stays where it is.
    /// </summary>
    public event EventHandler<WindowFailedEventArgs>? WindowFailed;

    /// <summary>
    /// Gets or sets what makes the icon of a panel's tab, or <see langword="null"/> for tabs without icons. Only the one of the
    /// main host is used.
    /// </summary>
    public Func<IDockable, IconSource?>? IconOf { get; set; }

    /// <inheritdoc/>
    public IDockingHost? Main => this.main;

    /// <inheritdoc/>
    public bool CanCreateHost => this.group.Windows.GetWindow(this.group.MainWindow) is not null;

    /// <inheritdoc/>
    public string? Placement
        => this.window is null ? null : this.group.Windows.GetWindowPlacementString(this.windowId) ?? this.lastPlacement;

    private AuraDockingHost MainOrSelf => this.main ?? this;

    /// <inheritdoc/>
    public void Show(UIElement content)
    {
        this.show(content);
        if (this.window is not null && !this.isShown)
        {
            // It is seen when it has something to show.
            this.isShown = true;
            this.ShowWindow(this.window);
        }
    }

    /// <inheritdoc/>
    public UIElement CreateTabs(IDock dock)
    {
        ArgumentNullException.ThrowIfNull(dock);

        var tabs = new DockTabs(this, dock, this.group, this.MainOrSelf.IconOf);
        this.group.Add(tabs);

        // Taking a window by its bar tells no dock that it was pressed.
        this.window?.Activated += (_, args) =>
        {
            if (args.WindowActivationState != WindowActivationState.Deactivated)
            {
                dock.Docker?.Use(dock);
            }
        };
        return tabs.View;
    }

    /// <inheritdoc/>
    public async Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true)
    {
        var host = await this.CreateFloatingAsync(DefaultSize, activate).ConfigureAwait(true);
        if (host is not null && placement is not null)
        {
            // A place that is on no display any more is moved over the main window.
            await host.MoveToAsync(placement).ConfigureAwait(true);
        }

        return host;
    }

    /// <inheritdoc/>
    public Task MoveToAsync(string placement)
        => this.window is null ? Task.CompletedTask : this.group.Windows.RestoreWindowPlacementAsync(this.windowId, placement);

    /// <inheritdoc/>
    public void Close()
    {
        if (this.window is null || this.isClosing)
        {
            return;
        }

        this.isClosing = true;
        this.window.View = null;
        _ = this.group.Windows.CloseWindowAsync(this.windowId);
    }

    /// <summary>
    /// Makes a host where a tab was dropped.
    /// </summary>
    /// <param name="position">The point of the screen, in physical pixels.</param>
    /// <param name="size">The size that the dock had.</param>
    /// <returns>The host, or <see langword="null"/> when there is no window.</returns>
    internal async Task<AuraDockingHost?> CreateHostAtAsync(SpatialPoint<PhysicalScreenSpace> position, Size size)
    {
        var host = await this.CreateFloatingAsync(size, activate: true).ConfigureAwait(true);
        if (host is not null)
        {
            await this.group.Windows.MoveWindowAsync(
                host.windowId,
                new PointInt32((int)Math.Round(position.Point.X), (int)Math.Round(position.Point.Y))).ConfigureAwait(true);
        }

        return host;
    }

    /// <summary>
    /// Tells the window of a floating host which parts of its title bar the tabs and the buttons use. The rest moves it.
    /// </summary>
    /// <param name="tabs">The width that the tabs use.</param>
    /// <param name="buttons">The width that the buttons use.</param>
    internal void SetTitleBarUse(double tabs, double buttons)
    {
        if (this.window is not null)
        {
            ShareTitleBar(this.window, tabs, buttons);
        }
    }

    /// <summary>
    /// Tells the window of a floating host how narrow it can be made.
    /// </summary>
    /// <param name="width">The width that the title bar of the dock needs.</param>
    internal void SetLeastWidth(double width) => this.window?.SetLeastWidth(Math.Max(width, MinimumSize.Width));

    /// <summary>
    /// Gives the border of a floating host's window the line of its dock.
    /// </summary>
    /// <param name="line">The brush of the line.</param>
    internal void ContinueLine(Brush line) => this.window?.SetBorderColor((line as SolidColorBrush)?.Color);

    /// <summary>
    /// Tells the docker where a drag has ended.
    /// </summary>
    /// <param name="end">Where it has ended.</param>
    internal void ReportDragEnd(DragEnd end) => this.DragEnded?.Invoke(this, new DragEndedEventArgs(end));

    // The title bar of the dock is the one of the window.
    private static void ShareTitleBar(ToolWindow window, double tabs, double buttons)
        => window.ExtendViewIntoTitleBar(DockPanel.WindowTitleBarHeight, DockPanel.Gap + tabs, DockPanel.Gap + buttons);

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Without a window the panel stays where it is, whatever the reason")]
    private async Task<AuraDockingHost?> CreateFloatingAsync(Size size, bool activate)
    {
        var owner = this.group.MainWindow;
        try
        {
            var created = await this.group.WindowFactory.CreateOwnedWindow<ToolWindow>(WindowCategory.Tool, owner).ConfigureAwait(true);
            created.Title = this.group.Windows.GetWindow(owner)?.Window.Title ?? string.Empty;
            created.SetSize(size, MinimumSize);

            // People press Esc for many reasons in a panel, and closing it is none of them.
            created.ClosesOnEscape = false;
            ShareTitleBar(created, tabs: 0, buttons: 0);
            return new AuraDockingHost(this.MainOrSelf, created, activate);
        }
        catch (Exception exception)
        {
            this.LogWindowFailed(exception);
            this.MainOrSelf.ReportWindowFailed(exception);
            return null;
        }
    }

    // A window that floats is never seen before the main one. It takes the focus only when somebody has just floated a panel.
    private void ShowWindow(ToolWindow floating)
    {
        if (this.group.Windows.GetWindow(this.group.MainWindow)?.Window.AppWindow is not { IsVisible: false } mainWindow)
        {
            if (this.activates)
            {
                floating.Activate();
            }
            else
            {
                floating.AppWindow.Show(activateWindow: false);
            }

            return;
        }

        mainWindow.Changed += OnMainWindowChanged;

        void OnMainWindowChanged(AppWindow sender, AppWindowChangedEventArgs args)
        {
            if (!sender.IsVisible && !this.isClosing)
            {
                return;
            }

            sender.Changed -= OnMainWindowChanged;
            if (!this.isClosing)
            {
                floating.AppWindow.Show(activateWindow: false);
            }
        }
    }

    private void OnRest(DispatcherQueueTimer sender, object args)
    {
        if (!this.isClosing)
        {
            this.PlacementChanged?.Invoke(this, EventArgs.Empty);
        }
    }

    private void ReportWindowFailed(Exception exception) => this.WindowFailed?.Invoke(this, new WindowFailedEventArgs(exception));

    private Task OnWindowClosingAsync(object? sender, WindowClosingEventArgs args)
    {
        if (args.WindowId == this.windowId)
        {
            this.lastPlacement = this.Placement;
        }
        else if (args.WindowId == this.group.MainWindow)
        {
            // This window goes with the main one, and nobody closed the panels in it.
            args.AddCompletionTask(approved =>
            {
                this.isClosing |= approved;
                return Task.CompletedTask;
            });
        }

        return Task.CompletedTask;
    }

    private Task OnWindowClosedAsync(object? sender, WindowClosedEventArgs args)
    {
        if (args.WindowId != this.windowId)
        {
            return Task.CompletedTask;
        }

        this.group.Windows.WindowClosing -= this.OnWindowClosingAsync;
        this.group.Windows.WindowClosed -= this.OnWindowClosedAsync;

        // WinUI holds what a timer calls, so the host would never be released.
        this.rest?.Stop();
        this.rest?.Tick -= this.OnRest;
        if (!this.isClosing)
        {
            this.isClosing = true;
            this.Closed?.Invoke(this, EventArgs.Empty);
        }

        return Task.CompletedTask;
    }
}
