// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;

namespace DroidNet.Docking;

/// <summary>
/// The place where docks live: a window, or a panel of another application. A docker has one main host, with the document and
/// the edges. Every other host is a floating one, made by a host, and shows one dock.
/// </summary>
/// <remarks>
/// A host owns everything between the mouse and the arrangement: the tabs and their look, how a tab is dragged, and the windows
/// or boxes. The docker knows none of it. It is told where a panel ended, and decides what that means.
/// <para>
/// All members are used on the UI thread of the docker.
/// </para>
/// </remarks>
public interface IDockingHost
{
    /// <summary>
    /// Occurs once when the drag of a tab has ended in a host. It does not occur when the drag was given up.
    /// </summary>
    public event EventHandler<DragEndedEventArgs>? DragEnded;

    /// <summary>
    /// Occurs when a person has closed this host alone. It occurs neither after <see cref="Close"/>, nor when the host goes
    /// together with its main host.
    /// </summary>
    public event EventHandler? Closed;

    /// <summary>
    /// Occurs when <see cref="Placement"/> is another one, because a person has moved this host or changed its size. It is told
    /// when the host rests, and not for each step.
    /// </summary>
    public event EventHandler? PlacementChanged;

    /// <summary>
    /// Gets the main host that this floating one belongs to, or <see langword="null"/> when this is a main host.
    /// </summary>
    public IDockingHost? Main { get; }

    /// <summary>
    /// Gets a value indicating whether this host can make others. When it cannot, nothing floats.
    /// </summary>
    public bool CanCreateHost { get; }

    /// <summary>
    /// Gets where this host is, in its own words, or <see langword="null"/> when it has nothing to say. The docker stores it and
    /// never reads it.
    /// </summary>
    public string? Placement { get; }

    /// <summary>
    /// Shows a content instead of the one that was shown before.
    /// </summary>
    /// <param name="content">The content.</param>
    public void Show(UIElement content);

    /// <summary>
    /// Makes the tabs of a dock. They show its panels in their order, and which one shows, and follow every change of the dock.
    /// </summary>
    /// <param name="dock">The dock, which this host shows.</param>
    /// <returns>The tabs.</returns>
    public UIElement CreateTabs(IDock dock);

    /// <summary>
    /// Makes another host for the same docker. It is empty.
    /// </summary>
    /// <param name="placement">
    /// The <see cref="Placement"/> that a host had before, or <see langword="null"/> to let this host choose.
    /// </param>
    /// <param name="activate">
    /// Whether people go on in the new host once it shows something. They do when they float a panel, and not when an arrangement
    /// comes back.
    /// </param>
    /// <returns>
    /// The new host, or <see langword="null"/> when none can be made. In that case this host has told the application why.
    /// </returns>
    public Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true);

    /// <summary>
    /// Puts this host, when it is a floating one, where another one was.
    /// </summary>
    /// <param name="placement">The <see cref="Placement"/> of the other one.</param>
    /// <returns>A task that completes when it is there.</returns>
    public Task MoveToAsync(string placement);

    /// <summary>
    /// Closes this host.
    /// </summary>
    public void Close();
}
