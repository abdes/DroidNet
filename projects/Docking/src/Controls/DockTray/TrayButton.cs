// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.WinUI.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace DroidNet.Docking.Controls;

/// <summary>
/// The name of a minimized panel, at an edge of the window. It has a line on the side of that edge, which is gray, and has the
/// accent color under the mouse.
/// </summary>
internal sealed partial class TrayButton : Button
{
    private const string LinePartName = "PartLine";
    private const string NamePartName = "PartName";
    private const double LineThickness = 3;

    /// <summary>
    /// Initializes a new instance of the <see cref="TrayButton"/> class.
    /// </summary>
    public TrayButton()
    {
        this.Style = (Style)Application.Current.Resources[nameof(TrayButton)];
    }

    /// <summary>
    /// Gets or sets the edge of the window that the name is at.
    /// </summary>
    public AnchorPosition Edge
    {
        get;
        set
        {
            field = value;
            this.ArrangeParts();
        }
    }

    /// <inheritdoc/>
    protected override void OnApplyTemplate()
    {
        base.OnApplyTemplate();
        this.ArrangeParts();
    }

    private void ArrangeParts()
    {
        if (this.GetTemplateChild(LinePartName) is not FrameworkElement line
            || this.GetTemplateChild(NamePartName) is not LayoutTransformControl name)
        {
            return;
        }

        // At the left and right edges the name is read from top to bottom, and the line stands beside it.
        var isUpright = this.Edge is AnchorPosition.Left or AnchorPosition.Right;
        name.Transform = new RotateTransform { Angle = isUpright ? 90 : 0 };
        line.Width = isUpright ? LineThickness : double.NaN;
        line.Height = isUpright ? double.NaN : LineThickness;
        line.HorizontalAlignment = this.Edge switch
        {
            AnchorPosition.Left => HorizontalAlignment.Left,
            AnchorPosition.Right => HorizontalAlignment.Right,
            _ => HorizontalAlignment.Stretch,
        };
        line.VerticalAlignment = this.Edge switch
        {
            AnchorPosition.Top => VerticalAlignment.Top,
            AnchorPosition.Bottom => VerticalAlignment.Bottom,
            _ => VerticalAlignment.Stretch,
        };
        name.Margin = this.Edge switch
        {
            AnchorPosition.Left => new Thickness(LineThickness, 0, 0, 0),
            AnchorPosition.Top => new Thickness(0, LineThickness, 0, 0),
            AnchorPosition.Right => new Thickness(0, 0, LineThickness, 0),
            _ => new Thickness(0, 0, 0, LineThickness),
        };
    }
}
