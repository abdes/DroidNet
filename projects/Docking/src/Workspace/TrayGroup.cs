// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking.Workspace;

/// <summary>
/// Represents a tray group within the docking workspace.
/// </summary>
/// <remarks>
/// The <see cref="TrayGroup"/> class is a specialized type of <see cref="DockGroup"/> that is used to manage tray segments within the docking workspace.
/// The orientation of a <see cref="TrayGroup"/> can only be set at creation and cannot be changed afterwards.
/// </remarks>
public sealed class TrayGroup : DockGroup
{
    /// <summary>
    /// Initializes a new instance of the <see cref="TrayGroup"/> class with the specified docker and anchor position.
    /// </summary>
    /// <param name="docker">The docker that manages this tray group.</param>
    /// <param name="position">The anchor position of the tray group.</param>
    /// <exception cref="ArgumentException">Thrown when the <paramref name="position"/> is <see cref="AnchorPosition.With"/> or <see cref="AnchorPosition.Center"/>.</exception>
    public TrayGroup(IDocker docker, AnchorPosition position)
        : base(
            docker,
            position is AnchorPosition.Left or AnchorPosition.Right ? DockGroupOrientation.Vertical : DockGroupOrientation.Horizontal)
    {
        if (position is AnchorPosition.With or AnchorPosition.Center)
        {
            throw new ArgumentException($"cannot use {position} for a {nameof(TrayGroup)}", nameof(position));
        }

        this.Position = position;
    }

    /// <summary>
    /// Gets the edge of the window that the tray is at.
    /// </summary>
    public AnchorPosition Position { get; }

    /// <summary>
    /// Gets the orientation of the tray group.
    /// </summary>
    /// <exception cref="InvalidOperationException">Thrown when attempting to set the orientation after creation.</exception>
    /// <remarks>
    /// The orientation of a <see cref="TrayGroup"/> can only be set at creation and cannot be changed afterwards.
    /// </remarks>
    public override DockGroupOrientation Orientation
    {
        get => base.Orientation;
        internal set => throw new InvalidOperationException($"the orientation of a {nameof(TrayGroup)} is only set at creation");
    }

    /// <inheritdoc/>
    public override string ToString() => $"{this.Position} TrayGroup {base.ToString()}";

    /// <summary>
    /// Adds a dock to the tray group with the specified anchor.
    /// </summary>
    /// <param name="dock">The dock to add.</param>
    /// <param name="anchor">The anchor specifying the position of the dock.</param>
    /// <exception cref="InvalidOperationException">Thrown when attempting to add a dock with an anchor in a tray group.</exception>
    internal override void AddDock(IDock dock, Anchor anchor)
        => throw new InvalidOperationException("cannot add a dock with an anchor in a tray group");
}
