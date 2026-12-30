// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

namespace DroidNet.Docking.Controls;

/// <summary>
/// The shape of a dock: one line that goes around the content and around the tab of the panel that shows, so that both are one
/// piece.
/// </summary>
/// <param name="size">The size of the dock.</param>
/// <param name="contentTop">Where the content begins, below the tabs.</param>
/// <param name="scale">The number of physical pixels in a device-independent one.</param>
/// <remarks>All positions are on whole physical pixels, because a line between them is blurred.</remarks>
internal sealed class DockOutline(Size size, double contentTop, double scale)
{
    /// <summary>
    /// The radius of the corners, which `DockCornerRadius` has for views that stand beside docks.
    /// </summary>
    public const double Radius = 5;

    /// <summary>
    /// Gets the thickness of the line.
    /// </summary>
    public double Thickness => Math.Max(1, Math.Round(scale, MidpointRounding.AwayFromZero)) / scale;

    /// <summary>
    /// Makes the shape of a dock with one panel, which needs no tab. The line goes around all of it.
    /// </summary>
    /// <returns>The shape.</returns>
    public Geometry WithoutTab()
    {
        var half = this.Thickness / 2;
        var (left, top, right, bottom) = (half, half, this.Snap(size.Width) - half, this.Snap(size.Height) - half);

        var shape = new Shape(new Point(left, bottom - Radius));
        shape.LineTo(left, top + Radius);
        shape.TurnRight(left + Radius, top);
        AddRightSide(shape, left, top, right, bottom);
        return shape.Close();
    }

    /// <summary>
    /// Makes the shape of a dock with several tabs. Without a tab to go around, the line goes around the content alone.
    /// </summary>
    /// <param name="tabLeft">Where the tab begins.</param>
    /// <param name="tabRight">Where the tab ends.</param>
    /// <param name="tabTop">Where the tabs begin, below the top of the dock.</param>
    /// <param name="fillsWindow">
    /// Whether the dock fills a window. The border of the window is its line then, and what is drawn goes from one side of the
    /// window to the other. The rest is outside.
    /// </param>
    /// <returns>The shape.</returns>
    public Geometry WithTab(double tabLeft, double tabRight, double tabTop, bool fillsWindow)
    {
        var half = this.Thickness / 2;
        var side = fillsWindow ? -Radius : half;
        var (left, right, bottom) = (side, this.Snap(size.Width) - side, this.Snap(size.Height) - side);
        var top = this.Snap(tabTop) + half;
        var content = this.Snap(contentTop) - half;

        // The end of the row belongs to the buttons, and a tab without room for its corners is hardly seen.
        var tabStart = this.Snap(tabLeft) + half;
        var tabEnd = Math.Min(this.Snap(tabRight) - half, right - (2 * Radius));
        var hasTab = tabEnd - tabStart > 2 * Radius;

        // The first tab has the left side of the dock. In a window it stands apart from the border.
        var isFirst = hasTab && !fillsWindow && this.Snap(tabLeft) < 2 * Radius;

        var shape = new Shape(new Point(left, bottom - Radius));
        if (isFirst)
        {
            shape.LineTo(left, top + Radius);
            shape.TurnRight(left + Radius, top);
        }
        else
        {
            shape.LineTo(left, content + Radius);
            shape.TurnRight(left + Radius, content);
        }

        if (hasTab)
        {
            if (!isFirst)
            {
                shape.LineTo(tabStart - Radius, content);
                shape.TurnLeft(tabStart, content - Radius);
                shape.LineTo(tabStart, top + Radius);
                shape.TurnRight(tabStart + Radius, top);
            }

            shape.LineTo(tabEnd - Radius, top);
            shape.TurnRight(tabEnd, top + Radius);
            shape.LineTo(tabEnd, content - Radius);
            shape.TurnLeft(tabEnd + Radius, content);
        }

        AddRightSide(shape, left, content, right, bottom);
        return shape.Close();
    }

    // From the upper right corner to the lower left one, where the line began.
    private static void AddRightSide(Shape shape, double left, double top, double right, double bottom)
    {
        shape.LineTo(right - Radius, top);
        shape.TurnRight(right, top + Radius);
        shape.LineTo(right, bottom - Radius);
        shape.TurnRight(right - Radius, bottom);
        shape.LineTo(left + Radius, bottom);
        shape.TurnRight(left, bottom - Radius);
    }

    private double Snap(double value) => Math.Round(value * scale) / scale;

    private sealed class Shape(Point start)
    {
        private readonly PathFigure figure = new() { StartPoint = start, IsClosed = true };

        public void LineTo(double x, double y) => this.figure.Segments.Add(new LineSegment { Point = new Point(x, y) });

        public void TurnRight(double x, double y) => this.Turn(x, y, SweepDirection.Clockwise);

        public void TurnLeft(double x, double y) => this.Turn(x, y, SweepDirection.Counterclockwise);

        public PathGeometry Close()
        {
            var geometry = new PathGeometry();
            geometry.Figures.Add(this.figure);
            return geometry;
        }

        private void Turn(double x, double y, SweepDirection direction)
            => this.figure.Segments.Add(new ArcSegment { Point = new Point(x, y), Size = new Size(Radius, Radius), SweepDirection = direction });
    }
}
