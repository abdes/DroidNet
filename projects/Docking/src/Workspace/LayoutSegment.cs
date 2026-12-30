// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Utils;

namespace DroidNet.Docking.Workspace;

/// <summary>
/// Represents a segment in the layout of a docking workspace.
/// </summary>
/// <remarks>
/// The <see cref="LayoutSegment"/> class provides the base implementation for layout segments within a docking workspace. It defines properties for orientation, stretching behavior, and the associated docker.
/// </remarks>
/// <param name="docker">The docker that manages this layout segment.</param>
/// <param name="orientation">The orientation of the layout segment.</param>
public abstract class LayoutSegment(IDocker docker, DockGroupOrientation orientation) : ILayoutSegment
{
    private static int nextId = 1;

    /// <summary>
    /// Gets the orientation of the layout segment.
    /// </summary>
    /// <remarks>
    /// The orientation determines how the segment is arranged within the layout. It can be horizontal, vertical, or undetermined.
    /// </remarks>
    public virtual DockGroupOrientation Orientation { get; internal set; } = orientation;

    /// <summary>
    /// Gets a value indicating whether the layout segment should stretch to fill the available space.
    /// </summary>
    /// <remarks>
    /// When <see langword="true"/>, the segment will expand to occupy any remaining space in the layout. This is useful for ensuring
    /// that the layout is fully utilized and that there are no gaps.
    /// </remarks>
    public virtual bool StretchToFill { get; internal set; }

    /// <summary>
    /// Gets the docker that manages this layout segment.
    /// </summary>
    public IDocker Docker { get; } = docker;

    /// <summary>
    /// Gets an identifier that tells this layout segment from the others when the workspace is dumped.
    /// </summary>
    public int DebugId { get; } = Interlocked.Increment(ref nextId);

    /// <summary>
    /// Gets or sets the width that what is drawn in this segment takes, or <see langword="null"/> when it follows the content.
    /// It is measured before each layout.
    /// </summary>
    internal Width? MeasuredWidth { get; set; }

    /// <summary>
    /// Gets or sets the height that what is drawn in this segment takes, or <see langword="null"/> when it follows the content.
    /// It is measured before each layout.
    /// </summary>
    internal Height? MeasuredHeight { get; set; }

    /// <inheritdoc/>
    public override string? ToString()
        => $"{this.Orientation.ToSymbol()}{(this.StretchToFill ? " *" : string.Empty)} {this.DebugId}";
}
