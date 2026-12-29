// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using System.Diagnostics;
using System.Diagnostics.CodeAnalysis;
using System.Reactive.Linq;
using DroidNet.Aura.Documents;
using DroidNet.Documents;
using DroidNet.Mvvm;
using DroidNet.Mvvm.Generators;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI.Xaml;
using Windows.Foundation;
using GridLength = Microsoft.UI.Xaml.GridLength;

namespace DroidNet.Aura;

/// <summary>
///     Represents the main shell view of the application, providing the main user interface and
///     handling window-related events.
/// </summary>
/// <remarks>
///     This class is responsible for initializing the main shell view, setting up the custom title
///     bar, and managing the minimum window width. It decorates the window with a custom title bar,
///     an icon, an optional main menu and a flyout menu for settings and theme selection.
/// </remarks>
[SuppressMessage("Design", "CA1001:Types that own disposable fields should be disposable", Justification = "The view owns the DocumentTabPresenter and disposes it in the Unloaded handler to match WinUI control lifetime semantics.")]
[ViewModel(typeof(MainShellViewModel))]
public sealed partial class MainShellView : INotifyPropertyChanged
{
    // Epsilon (in device-independent pixels) used when comparing GridLength widths
    private const double WidthEpsilon = 0.5;

    private ILogger logger = NullLogger<MainShellView>.Instance;
    private double minWindowWidth;

    // Holds the subscription for titlebar/layout observables so we can dispose it on Unloaded
    private IDisposable? titlebarSubscription;
    private IDocumentTabSource? cachedTabSource;
    private DocumentTabPresenter? documentTabPresenter;

    private Window? titleBarWindow;
    private bool titleBarWindowClosed;

    /// <summary>
    /// Initializes a new instance of the <see cref="MainShellView"/> class.
    /// </summary>
    public MainShellView()
    {
        this.InitializeComponent();

        var uiContext = SynchronizationContext.Current
            ?? throw new InvalidOperationException("SynchronizationContext.Current is null; ensure constructor runs on UI thread.");

        this.Loaded += (_, _) =>
        {
            this.TitleBarHost.Content = this.CustomTitleBar;
            this.logger = this.ViewModel?.LoggerFactory?.CreateLogger<MainShellView>() ?? NullLogger<MainShellView>.Instance;
            this.LogLoaded();

            // Adjust height of the title bar row
            var singleRowHeight = this.ViewModel?.Context?.Decorations?.TitleBar?.Height ?? 32.0;
            var withDocumentTabs = this.ViewModel?.Context?.Decorations?.TitleBar?.WithDocumentTabs == true;
            this.TitleBarRow.Height = new GridLength(singleRowHeight);
            this.DocumentTabsRow.Height = withDocumentTabs ? new GridLength(singleRowHeight) : new GridLength(0);
            this.AppIcon.Margin = withDocumentTabs ? new Thickness(8, 8, 12, 8) : new Thickness(4, 4, 8, 4);

            // ViewModel is now properly set up; Update the logger if the ViewModel changes for consistency
            this.ViewModelChanged -= this.InitializeLogger; // Should not be needed, but ensure no duplicates
            this.ViewModelChanged += this.InitializeLogger;
            if (this.ViewModel is { } viewModel)
            {
                viewModel.PropertyChanged += this.OnShellPropertyChanged;
            }

            this.UpdateTitleBarHost();

            this.ObserveTitleBar(uiContext);

            // Ensure the TabStrip always has the correct WindowId, even if the DocumentTabPresenter is not created.
            // This prevents "stale" or "invalid" WindowId issues in the TabDragCoordinator.
            if (this.ViewModel?.Context is { } managedWindow)
            {
                this.DocumentTabStrip.WindowId = managedWindow.Id;
            }

            this.AttachDocumentServiceHandlers();
        };

        this.Unloaded += (_, _) =>
        {
            this.TitleBarHost.Content = null;
            this.ViewModelChanged -= this.InitializeLogger;
            if (this.ViewModel is { } viewModel)
            {
                viewModel.PropertyChanged -= this.OnShellPropertyChanged;
            }

            this.DetachTitleBarWindow();

            this.ForgetTitleBar();
            this.DetachDocumentServiceHandlers();

            this.LogUnloaded();
        };
    }

    /// <inheritdoc/>
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <summary>
    /// Gets the minimum width of the window.
    /// </summary>
    public double MinWindowWidth => this.minWindowWidth;

    /// <summary>
    /// Gets the width to reserve for the caption buttons, in view pixels, from the title bar's right inset in physical
    /// pixels.
    /// </summary>
    /// <param name="rightInset">The title bar's right inset, in physical pixels.</param>
    /// <param name="scale">The view's rasterization scale.</param>
    /// <returns>
    /// The width; <see langword="null"/> when the inputs make none, as while the window changes its display state and
    /// its scale reads 0.
    /// </returns>
    internal static double? ReservedRightWidth(double rightInset, double scale)
    {
        var width = rightInset / scale;
        return scale > 0 && double.IsFinite(width) && width >= 0 ? width : null;
    }

    private void InitializeLogger(object? sender, ViewModelChangedEventArgs<MainShellViewModel> args)
    {
        _ = sender; // unused
        if (args.OldValue is { } oldViewModel)
        {
            oldViewModel.PropertyChanged -= this.OnShellPropertyChanged;
        }

        if (this.ViewModel is { } newViewModel)
        {
            newViewModel.PropertyChanged += this.OnShellPropertyChanged;
        }

        this.logger = this.ViewModel?.LoggerFactory?.CreateLogger<MainShellView>() ?? NullLogger<MainShellView>.Instance;

        // Log that the instance logger was replaced (this helps track log sinks/lifetimes)
        this.LogLoggerInitialized();
        this.UpdateTitleBarHost();
    }

    private void OnShellPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        _ = sender;
        if (args.PropertyName == nameof(MainShellViewModel.ShowCustomTitleBar))
        {
            this.UpdateTitleBarHost();
        }
        else if (args.PropertyName == nameof(MainShellViewModel.DocumentTabSource))
        {
            // The application may bind the window's tabs from any thread.
            _ = this.DispatcherQueue.TryEnqueue(this.AttachDocumentServiceHandlers);
        }
    }

    private void UpdateTitleBarHost()
    {
        var window = this.ViewModel?.Window;
        if (!ReferenceEquals(this.titleBarWindow, window))
        {
            this.DetachTitleBarWindow();
            this.titleBarWindow = window;
            window?.Closed += this.OnTitleBarWindowClosed;
        }

        if (!this.titleBarWindowClosed)
        {
            window?.SetTitleBar(this.ViewModel?.ShowCustomTitleBar == true ? this.TitleBarDragSurface : null);
        }
    }

    private void OnTitleBarWindowClosed(object sender, WindowEventArgs args)
    {
        _ = sender;
        _ = args;
        this.titleBarWindowClosed = true;
        this.ForgetTitleBar();
    }

    private void DetachTitleBarWindow()
    {
        if (this.titleBarWindow is { } window)
        {
            if (!this.titleBarWindowClosed)
            {
                window.SetTitleBar(titleBar: null);
            }

            window.Closed -= this.OnTitleBarWindowClosed;
            this.titleBarWindow = null;
        }

        this.titleBarWindowClosed = false;
    }

    private void ObserveTitleBar(SynchronizationContext uiContext)
    {
        IObservable<string> ObserveWindowSize()
        {
            var window = this.ViewModel?.Window;
            Debug.Assert(window is not null, "expecting a properly setup ViewModel when loaded");
            return Observable
                .FromEventPattern<TypedEventHandler<object, WindowSizeChangedEventArgs>, WindowSizeChangedEventArgs>(
                h => h.Invoke,
                h => window.SizeChanged += h,
                h => window.SizeChanged -= h)
                .Select(_ => "Window.SizeChanged");
        }

        IObservable<string> ObserveTitleBarLoaded() => Observable
            .FromEventPattern<RoutedEventHandler, RoutedEventArgs>(
                h => this.CustomTitleBar.Loaded += h,
                h => this.CustomTitleBar.Loaded -= h)
            .Select(_ => "CustomTitleBar.Loaded");

        IObservable<string> ObserveTitleBarSize() => Observable
            .FromEventPattern<SizeChangedEventHandler, SizeChangedEventArgs>(
                h => this.CustomTitleBar.SizeChanged += h,
                h => this.CustomTitleBar.SizeChanged -= h)
            .Select(_ => "CustomTitleBar.SizeChanged");

        IObservable<string> ObservePrimaryCommandsSize() => Observable
            .FromEventPattern<SizeChangedEventHandler, SizeChangedEventArgs>(
                h => this.PrimaryCommands.SizeChanged += h,
                h => this.PrimaryCommands.SizeChanged -= h)
            .Select(_ => "PrimaryCommands.SizeChanged");

        IObservable<string> ObserveSecondaryCommandsSize() => Observable
            .FromEventPattern<SizeChangedEventHandler, SizeChangedEventArgs>(
                h => this.SecondaryCommands.SizeChanged += h,
                h => this.SecondaryCommands.SizeChanged -= h)
            .Select(_ => "SecondaryCommands.SizeChanged");

        // Merge the observables and throttle the events
        var throttledObservable =
            ObserveWindowSize()
            .Merge(ObserveTitleBarLoaded())
            .Merge(ObserveTitleBarSize())
            .Merge(ObservePrimaryCommandsSize())
            .Merge(ObserveSecondaryCommandsSize())
            .Throttle(TimeSpan.FromMilliseconds(10))
            .ObserveOn(uiContext)
            .Select(evt => evt);

        // Subscribe to the throttled observable to call SetupCustomTitleBar
        this.LogObservablesSubscribed();

        // Dispose any previous subscription before creating a new one (defensive)
        this.titlebarSubscription?.Dispose();
        this.titlebarSubscription = throttledObservable.Subscribe(eventType =>
        {
            this.LogThrottledTitlebarEvent(eventType);

            if (!this.IsLoaded || this.titleBarWindowClosed)
            {
                return; // Skip scheduling when the title bar has already been unloaded (window closing).
            }

            if (this.ViewModel?.ShowCustomTitleBar != true)
            {
                return; // The window has no Aura title bar: nothing of it is in the visual tree.
            }

            this.SetupCustomTitleBar();
            this.SetWindowMinWidth();
            this.UpdateSecondaryCommandsVisibilityWithHysteresis();
        });
    }

    private void AttachDocumentServiceHandlers()
    {
        var ds = this.ViewModel?.DocumentTabSource;
        if (ReferenceEquals(ds, this.cachedTabSource))
        {
            return; // nothing to do
        }

        // Detach from previous
        this.DetachDocumentServiceHandlers();

        if (ds is null)
        {
            this.cachedTabSource = null;
            return;
        }

        // Only create the presenter if the window is configured to show document tabs.
        // This prevents creating unnecessary presenters for windows like the Project Explorer.
        if (this.ViewModel?.Context?.Decorations?.TitleBar?.WithDocumentTabs != true)
        {
            this.cachedTabSource = null;
            return;
        }

        this.cachedTabSource = ds;
        if (this.ViewModel?.Context is not null)
        {
            this.documentTabPresenter = new DocumentTabPresenter(this.DocumentTabStrip, ds, this.ViewModel.Context, this.DispatcherQueue, this.logger, this.ViewModel.DocumentTransfers);
        }
    }

    private void DetachDocumentServiceHandlers()
    {
        if (this.cachedTabSource is not null)
        {
            // Presenter owns event subscriptions; nothing to unsubscribe here.
            this.cachedTabSource = null;
        }

        // Dispose the presenter which will unsubscribe from events and clear tabs
        this.documentTabPresenter?.Dispose();
        this.documentTabPresenter = null;
    }

    private void ForgetTitleBar()
    {
        this.titlebarSubscription?.Dispose();
        this.titlebarSubscription = null;
    }

    /// <summary>
    /// Sets up the custom title bar for the window.
    /// </summary>
    /// <remarks>
    /// <para>
    /// Configures the custom title bar layout with system caption button reservation.
    /// The title bar uses a 5-column Grid layout:
    /// </para>
    /// <code>
    /// <![CDATA[
    /// Title Bar Grid Layout (5 columns)
    /// ═══════════════════════════════════════════════════════════════════════════
    ///
    /// Visual Layout:
    /// ┌────────────────────────────────────────────────────────────────────────┐
    /// │ ┌──────┬──────────────┬──────────────────┬─────────┬─────────────────┐ │
    /// │ │ Icon │ PrimaryCmd   │   Drag Area (*)  │Secondary│SystemReservedRt │ │
    /// │ │ Auto │ Auto         │   Expands        │ Auto    │ Dynamic (Empty) │ │
    /// │ │  0   │      1       │        2         │    3    │        4        │ │
    /// │ └──────┴──────────────┴──────────────────┴─────────┴─────────────────┘ │
    /// │                                                    ▲                   │
    /// │                                                    └─ System buttons   │
    /// │                                                       drawn HERE by OS │
    /// └────────────────────────────────────────────────────────────────────────┘
    ///
    /// Column Details:
    /// - Column 0: IconColumn (Width="Auto") - Window icon
    /// - Column 1: PrimaryCommandsColumn (Width="Auto") - MenuBar/ExpandableMenuBar
    /// - Column 2: DragColumn (Width="*", MinWidth="48") - Draggable area
    /// - Column 3: SecondaryCommandsColumn (Width="Auto") - Settings menu button
    /// - Column 4: SystemReservedRight (Width=Dynamic) - Empty space for system buttons
    ///
    /// The SystemReservedRight column width is set to appWindow.TitleBar.RightInset
    /// to reserve space where Windows draws the minimize, maximize, and close buttons.
    /// UpdateLayout() is called after setting this width to force Grid recalculation.
    /// ]]>
    /// </code>
    /// <para><b>Note:</b></para>
    /// <para>
    /// The SDK TitleBar host manages interactive regions automatically. The
    /// document <c>TabStrip</c> and command panels are explicitly non-draggable;
    /// Aura retains its own row heights and caption-button reservation.
    /// </para>
    /// </remarks>
    private void SetupCustomTitleBar()
    {
        Debug.Assert(this.IsLoaded, "SetupCustomTitleBar should only be called when the view is loaded.");
        Debug.Assert(this.ViewModel?.Window is not null, "expecting a properly setup ViewModel when loaded");

        this.LogSetupCustomTitleBarInvoked();

        var appWindow = this.ViewModel.Window.AppWindow;
        var scaleAdjustment = this.CustomTitleBar.XamlRoot.RasterizationScale;

        UpdateSystemReservedWidthIfChanged();

        void UpdateSystemReservedWidthIfChanged()
        {
            // The system insets tell us how much space Windows needs for the caption buttons.
            // We must reserve this full space with empty padding columns.
            // A window changing its display state can report a scale of 0; the width is set again on the next change.
            if (ReservedRightWidth(appWindow.TitleBar.RightInset, scaleAdjustment) is not { } rightInset)
            {
                return;
            }

            var previousReserved = this.SystemReservedRight.Width.Value;

            // Only update the reserved width when the numeric value meaningfully changed. Re-assigning
            // the same GridLength can provoke layout; guard with an epsilon compare to reduce churn.
            if (double.IsNaN(previousReserved) || Math.Abs(previousReserved - rightInset) > WidthEpsilon)
            {
                this.SystemReservedRight.Width = new GridLength(rightInset);
                this.CustomTitleBar.UpdateLayout(); // Force layout recalculation
                this.LogCustomTitleBarLayout(scaleAdjustment, rightInset);
            }
            else
            {
                this.LogSystemReservedWidthUnchanged(previousReserved, rightInset);
            }
        }
    }

    private void SetWindowMinWidth()
    {
        var computedMinWidth = this.IconColumn.ActualWidth +
                      this.PrimaryCommands.ActualWidth + this.DragColumn.MinWidth +
                      this.SecondaryCommands.ActualWidth +
                      this.SystemReservedRight.Width.Value;
        if (Math.Abs(this.minWindowWidth - computedMinWidth) >= 0.5f)
        {
            this.minWindowWidth = computedMinWidth;
            this.PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(this.MinWindowWidth)));

            // Ensure the host window enforces the computed minimum width through the shared
            // window manager so presenter constraints stay in sync with Aura's window state.
            if (this.ViewModel?.WindowManagerService is { } windowManager && this.ViewModel?.Context is { } managedWindow)
            {
                var enforcedMinimumWidth = (int)Math.Ceiling(computedMinWidth);
                var minimumHeight = managedWindow.MinimumHeight;
                _ = windowManager.SetWindowMinimumSizeAsync(managedWindow.Id, enforcedMinimumWidth, minimumHeight);
            }

            this.LogSetWindowMinWidth();
        }
    }

    /// <summary>
    /// Update the visibility of the SecondaryCommands panel with hysteresis around
    /// the computed MinWindowWidth threshold. This breaks the circular dependency
    /// between the VisualState system and MinWindowWidth that caused layout churn.
    /// </summary>
    private void UpdateSecondaryCommandsVisibilityWithHysteresis()
    {
        var scaleAdjustment = this.CustomTitleBar?.XamlRoot?.RasterizationScale ?? 1.0;
        var deviceWindowWidth = this.ViewModel?.Window?.AppWindow.Size.Width ?? 0;
        var windowWidth = deviceWindowWidth / scaleAdjustment;
        if (double.IsNaN(windowWidth) || windowWidth <= 0.0)
        {
            return;
        }

        // Threshold that must be satisfied before secondary can be shown
        var thresholdWithoutSecondary =
            this.IconColumn.ActualWidth +
            this.PrimaryCommands.ActualWidth +
            this.DragColumn.MinWidth +
            this.SystemReservedRight.Width.Value;

        // Latest measurement and remembered width (for when collapsed)
        var secondaryWidth = this.SecondaryCommands.ActualWidth;

        var currentlyVisible = this.SecondaryCommands.Visibility is Visibility.Visible;
        var requiredWidthToShowSecondary = thresholdWithoutSecondary + secondaryWidth;

        var targetVisible = secondaryWidth > 0.0 && windowWidth >= requiredWidthToShowSecondary;

        // Apply decision once
        var newVisibility = targetVisible ? Visibility.Visible : Visibility.Collapsed;

        // Apply only if it changed
        if (this.SecondaryCommands.Visibility != newVisibility)
        {
            this.SecondaryCommands.Visibility = newVisibility;
        }

        // Single log statement with all relevant info
        this.LogSecondaryCommandsInfo(newVisibility, currentlyVisible, windowWidth, requiredWidthToShowSecondary);
    }
}
