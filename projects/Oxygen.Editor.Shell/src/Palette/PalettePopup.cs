// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls.Primitives;
using Windows.Foundation;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>Shows a window's command palette over its frame, at the top.</summary>
/// <remarks>When it goes, the popup gives the focus back to the element that had it.</remarks>
public sealed class PalettePopup
{
    private const double Width = 560;
    private const double Margin = 6;

    private readonly FrameworkElement frame;
    private readonly PaletteViewModel palette;
    private Popup? popup;

    private PalettePopup(FrameworkElement frame, PaletteViewModel palette)
    {
        this.frame = frame;
        this.palette = palette;
        palette.PropertyChanged += this.OnPalettePropertyChanged;
        frame.SizeChanged += (_, _) => this.Place();
    }

    /// <summary>Shows a palette over a window's frame whenever it opens.</summary>
    /// <param name="frame">The window's frame, the element that holds every part of the window.</param>
    /// <param name="palette">The window's palette.</param>
    public static void Attach(FrameworkElement frame, PaletteViewModel palette)
    {
        ArgumentNullException.ThrowIfNull(frame);
        ArgumentNullException.ThrowIfNull(palette);
        _ = new PalettePopup(frame, palette);
    }

    private void OnPalettePropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (!string.Equals(args.PropertyName, nameof(PaletteViewModel.IsOpen), StringComparison.Ordinal))
        {
            return;
        }

        if (this.palette.IsOpen)
        {
            this.Show();
        }
        else
        {
            this.popup?.IsOpen = false;
        }
    }

    // A click beside the palette lets it go, as a menu.
    private void Show()
    {
        if (this.popup is null)
        {
            this.popup = new Popup
            {
                XamlRoot = this.frame.XamlRoot,
                Child = new PaletteView(this.palette),
                IsLightDismissEnabled = true,
                ShouldConstrainToRootBounds = true,
            };
            this.popup.Closed += (_, _) => this.palette.Close();
        }

        ((FrameworkElement)this.popup.Child).RequestedTheme = this.frame.ActualTheme;
        this.Place();
        this.popup.IsOpen = true;
    }

    private void Place()
    {
        if (this.popup is not { Child: FrameworkElement view } shown)
        {
            return;
        }

        var origin = this.frame.TransformToVisual(visual: null).TransformPoint(new Point(0, 0));
        view.Width = Math.Max(0, Math.Min(Width, this.frame.ActualWidth - (2 * Margin)));
        shown.HorizontalOffset = origin.X + ((this.frame.ActualWidth - view.Width) / 2);
        shown.VerticalOffset = origin.Y + Margin;
    }
}
