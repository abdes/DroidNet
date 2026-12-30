// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Workspace;

namespace DroidNet.Docking;

/// <summary>
/// Represents an abstract base class for layout engines that manage the layout of dockable entities within a workspace.
/// </summary>
/// <remarks>
/// The docker walks through its arrangement and calls the methods in the order of the layout. A derived class makes controls, or
/// something else, out of these calls.
/// </remarks>
public abstract class LayoutEngine
{
    private readonly Stack<LayoutFlow> flows = new();

    /// <summary>
    /// Gets the current layout flow.
    /// </summary>
    public LayoutFlow CurrentFlow => this.flows.Peek();

    /// <summary>
    /// Starts the layout process for the specified layout segment.
    /// </summary>
    /// <param name="segment">The layout segment to start the layout for.</param>
    /// <returns>A <see cref="LayoutFlow"/> representing the started layout flow.</returns>
    public abstract LayoutFlow StartLayout(ILayoutSegment segment);

    /// <summary>
    /// Places a dock within the current layout.
    /// </summary>
    /// <param name="dock">The dock to place.</param>
    public abstract void PlaceDock(IDock dock);

    /// <summary>
    /// Places a tray within the current layout.
    /// </summary>
    /// <param name="tray">The tray to place.</param>
    public abstract void PlaceTray(TrayGroup tray);

    /// <summary>
    /// Places a floating dock, which another host than the main one shows. It is called after everything else was placed,
    /// for each floating dock and in every layout.
    /// </summary>
    /// <param name="dock">The dock to place.</param>
    /// <param name="host">The host that shows it.</param>
    public abstract void PlaceFloatingDock(IDock dock, IDockingHost host);

    /// <summary>
    /// Starts a new layout flow for the specified layout segment.
    /// </summary>
    /// <param name="segment">The layout segment to start the flow for.</param>
    /// <returns>A <see cref="LayoutFlow"/> representing the started layout flow.</returns>
    public abstract LayoutFlow StartFlow(ILayoutSegment segment);

    /// <summary>
    /// Ends the current layout flow.
    /// </summary>
    public abstract void EndFlow();

    /// <summary>
    /// Ends the layout process.
    /// </summary>
    public abstract void EndLayout();

    /// <summary>
    /// Forgets the flows of the previous layout.
    /// </summary>
    internal void Reset() => this.flows.Clear();

    /// <summary>
    /// Pushes a new layout flow onto the stack.
    /// </summary>
    /// <param name="state">The layout flow to push onto the stack.</param>
    internal void PushFlow(LayoutFlow state) => this.flows.Push(state);

    /// <summary>
    /// Pops the current layout flow from the stack.
    /// </summary>
    internal void PopFlow() => _ = this.flows.Pop();
}
