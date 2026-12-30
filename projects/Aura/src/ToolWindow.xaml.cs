// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Runtime.InteropServices;
using DroidNet.Aura.Windowing;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Windows.Foundation;
using Windows.Graphics;
using Windows.System;
using WinRT.Interop;
using Color = Windows.UI.Color;

namespace DroidNet.Aura;

/// <summary>
///     A small window for a tool that is used beside another window: a thin title bar with a close button, and the view
///     it is given.
/// </summary>
/// <remarks>
///     Create it with <see cref="Windowing.IWindowFactory.CreateOwnedWindow{TWindow}"/> and
///     <see cref="WindowCategory.Tool"/>, so that it belongs to the window it was opened from. Give it a
///     <see cref="Window.Title"/> and a <see cref="View"/>, and activate it. Esc closes it, unless something in the view
///     uses the key.
/// </remarks>
public sealed partial class ToolWindow : Window
{
    // The border color of a window, as the Desktop Window Manager knows it, and the value that means its own choice.
    private const uint BorderColorAttribute = 34;
    private const uint DefaultBorderColor = 0xFFFFFFFF;

    private const int DefaultWidth = 280;
    private const int DefaultHeight = 320;

    private readonly IWindowManagerService windowManager;

    /// <summary>
    ///     Initializes a new instance of the <see cref="ToolWindow"/> class.
    /// </summary>
    /// <param name="windowManager">The window manager, which closes the window.</param>
    public ToolWindow(IWindowManagerService windowManager)
    {
        ArgumentNullException.ThrowIfNull(windowManager);
        this.windowManager = windowManager;

        this.InitializeComponent();
        this.ExtendsContentIntoTitleBar = true;
        this.AppWindow.TitleBar.PreferredHeightOption = TitleBarHeightOption.Collapsed;
        this.SetTitleBar(this.DragArea);
        this.Activated += this.OnActivated;

        var scale = GetDpiForWindow(WindowNative.GetWindowHandle(this)) / 96.0;
        this.AppWindow.Resize(new SizeInt32((int)(DefaultWidth * scale), (int)(DefaultHeight * scale)));
    }

    /// <summary>
    ///     Gets or sets a value indicating whether Esc closes the window. It does by default. A window whose view has its
    ///     own use for the key, or that is not opened for a moment only, turns it off.
    /// </summary>
    public bool ClosesOnEscape { get; set; } = true;

    /// <summary>
    ///     Gets or sets what the window shows under its title.
    /// </summary>
    public UIElement? View
    {
        get => this.ViewPresenter.Content as UIElement;
        set => this.ViewPresenter.Content = value;
    }

    /// <summary>
    ///     Gives the view the whole window, for a view that has a title bar of its own. The window shows neither its title nor
    ///     its close button then, so the view needs a way to close it.
    /// </summary>
    /// <param name="height">The height of the bar of the view.</param>
    /// <param name="left">How much of the bar the view uses from its left end.</param>
    /// <param name="right">How much of the bar the view uses from its right end. What is between moves the window.</param>
    public void ExtendViewIntoTitleBar(double height, double left, double right)
    {
        this.TitleRow.Height = new GridLength(height);
        this.CloseButton.Visibility = Visibility.Collapsed;
        Grid.SetRow(this.ViewPresenter, 0);
        Grid.SetRowSpan(this.ViewPresenter, 2);
        this.TitleText.Visibility = Visibility.Collapsed;
        this.DragArea.Margin = new Thickness(left, 0, right, 0);
    }

    /// <summary>
    ///     Gives the border of the window a color, for a view whose own line it continues.
    /// </summary>
    /// <param name="color">The color, or <see langword="null"/> for the one that Windows chooses.</param>
    /// <remarks>Windows 10 has no such border, and nothing changes there.</remarks>
    public void SetBorderColor(Color? color)
    {
        var value = color is { } chosen ? (uint)(chosen.R | (chosen.G << 8) | (chosen.B << 16)) : DefaultBorderColor;
        _ = DwmSetWindowAttribute(WindowNative.GetWindowHandle(this), BorderColorAttribute, in value, sizeof(uint));
    }

    /// <summary>
    ///     Sizes the window around its middle, so that a new one stays over its owner, and sets how small it can be made.
    /// </summary>
    /// <param name="size">The size, in device-independent pixels.</param>
    /// <param name="minimum">The smallest size, in device-independent pixels.</param>
    public void SetSize(Size size, Size minimum)
    {
        var scale = GetDpiForWindow(WindowNative.GetWindowHandle(this)) / 96.0;
        if (this.AppWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.PreferredMinimumWidth = (int)(minimum.Width * scale);
            presenter.PreferredMinimumHeight = (int)(minimum.Height * scale);
        }

        var width = (int)(size.Width * scale);
        var height = (int)(size.Height * scale);
        this.AppWindow.MoveAndResize(new RectInt32(
            this.AppWindow.Position.X + ((this.AppWindow.Size.Width - width) / 2),
            this.AppWindow.Position.Y + ((this.AppWindow.Size.Height - height) / 2),
            width,
            height));
    }

    /// <summary>
    ///     Sets how narrow the window can be made, and widens it when it is narrower already.
    /// </summary>
    /// <param name="width">The width of what the window shows, in device-independent pixels.</param>
    public void SetLeastWidth(double width)
    {
        var scale = GetDpiForWindow(WindowNative.GetWindowHandle(this)) / 96.0;
        var frame = this.AppWindow.Size.Width - this.AppWindow.ClientSize.Width;
        var least = (int)Math.Ceiling(width * scale) + frame;
        if (this.AppWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.PreferredMinimumWidth = least;
        }

        if (this.AppWindow.Size.Width < least)
        {
            this.AppWindow.Resize(new SizeInt32(least, this.AppWindow.Size.Height));
        }
    }

    [LibraryImport("user32.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial uint GetDpiForWindow(nint hwnd);

    [LibraryImport("dwmapi.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial int DwmSetWindowAttribute(nint hwnd, uint attribute, in uint value, uint size);

    private void OnActivated(object sender, WindowActivatedEventArgs args)
    {
        // A window does not tell when its title changes. One that has closed is deactivated once more, without a title.
        var isActive = args.WindowActivationState != WindowActivationState.Deactivated;
        if (isActive)
        {
            this.TitleText.Text = this.Title;
        }

        // The bar of the window in use stands out, as in every window.
        this.TitleText.Opacity = isActive ? 1 : 0.6;
    }

    private void OnKeyDown(object sender, KeyRoutedEventArgs args)
    {
        if (this.ClosesOnEscape && args.Key == VirtualKey.Escape)
        {
            args.Handled = true;
            this.RequestClose();
        }
    }

    private void OnCloseClick(object sender, RoutedEventArgs args) => this.RequestClose();

    // Asks as the system's own close button does: somebody may want to keep the window open.
    private async void RequestClose() => _ = await this.windowManager.CloseWindowAsync(this.AppWindow.Id).ConfigureAwait(true);
}
