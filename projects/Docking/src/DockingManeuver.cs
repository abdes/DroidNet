// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using Windows.Foundation;

namespace DroidNet.Docking;

/// <summary>
/// The moving of panels by choosing: it starts with the button of a panel, and ends with a choice or without one. Meanwhile one
/// dock is aimed at, and it alone offers the choices.
/// </summary>
public sealed partial class DockingManeuver : ObservableObject
{
    private readonly IDocker docker;
    private readonly IDockable? shown;
    private readonly Dictionary<IDock, Func<Rect>> targets = [];

    /// <summary>
    /// Initializes a new instance of the <see cref="DockingManeuver"/> class.
    /// </summary>
    /// <param name="docker">The docker whose panels are moved.</param>
    /// <param name="source">The dock they are moved out of.</param>
    internal DockingManeuver(IDocker docker, IDock source)
    {
        this.docker = docker;
        this.Source = source;
        this.shown = source.ActiveDockable;
        this.Aimed = source;
    }

    /// <summary>
    /// Gets the dock that the panels are moved out of.
    /// </summary>
    public IDock Source { get; }

    /// <summary>
    /// Gets or sets a value indicating whether all the panels of the dock are moved, and not only the one that shows.
    /// </summary>
    [ObservableProperty]
    public partial bool MovesAll { get; set; }

    /// <summary>
    /// Gets or sets the dock that offers the choices.
    /// </summary>
    [ObservableProperty]
    public partial IDock Aimed { get; set; }

    /// <summary>
    /// Gets the panels that are moved.
    /// </summary>
    public IReadOnlyList<IDockable> Panels
        => this.Source.Dockables.Where(panel => this.MovesAll || panel == this.shown).ToList();

    /// <summary>
    /// Makes a dock known that can be aimed at with the arrow keys.
    /// </summary>
    /// <param name="dock">The dock.</param>
    /// <param name="bounds">Tells where the dock is, in the same coordinates for all docks.</param>
    public void OfferTarget(IDock dock, Func<Rect> bounds) => this.targets[dock] = bounds;

    /// <summary>
    /// Forgets a dock that can no longer be aimed at.
    /// </summary>
    /// <param name="dock">The dock.</param>
    public void WithdrawTarget(IDock dock) => _ = this.targets.Remove(dock);

    /// <summary>
    /// Aims at the nearest dock in a direction. When there is none, the aim stays.
    /// </summary>
    /// <param name="direction">The direction: left, right, top or bottom.</param>
    public void AimTowards(AnchorPosition direction)
    {
        if (!this.targets.TryGetValue(this.Aimed, out var bounds))
        {
            // Nothing is aimed at in the main host while a floating dock is moved.
            this.Aimed = this.targets.Keys.FirstOrDefault() ?? this.Aimed;
            return;
        }

        var from = bounds();
        IDock? nearest = null;
        var shortest = double.PositiveInfinity;
        foreach (var (dock, area) in this.targets)
        {
            if (dock != this.Aimed && Distance(from, area(), direction) is { } distance && distance < shortest)
            {
                nearest = dock;
                shortest = distance;
            }
        }

        this.Aimed = nearest ?? this.Aimed;
    }

    /// <summary>
    /// Moves the panels to a side of the dock that is aimed at, or into it as tabs, and ends. On the dock that they come from, a
    /// side is an edge of the main host.
    /// </summary>
    /// <param name="position">The side, or <see cref="AnchorPosition.With"/> to become tabs.</param>
    public void Choose(AnchorPosition position)
    {
        var panels = this.Panels;
        var relativeTo = this.Aimed == this.Source ? null : this.Aimed.ActiveDockable;
        if (panels.Count == 0
            || (relativeTo is null && position == AnchorPosition.With)
            || (this.Aimed == this.Source && this.Source.State == DockingState.Floating))
        {
            return;
        }

        this.docker.LeaveDockingMode();

        var anchor = new Anchor(position, relativeTo);
        try
        {
            this.docker.Move(panels, anchor);
            anchor = null; // The dock owns it now
        }
        finally
        {
            anchor?.Dispose();
        }
    }

    /// <summary>
    /// Shows the panels in another host, and ends.
    /// </summary>
    /// <returns>A <see cref="Task"/> representing the asynchronous operation.</returns>
    public async Task FloatAsync()
    {
        var panels = this.Panels;
        if (panels.Count == 0 || !this.docker.Host.CanCreateHost || this.Source.State == DockingState.Floating)
        {
            return;
        }

        this.docker.LeaveDockingMode();
        _ = await this.docker.FloatAsync(panels).ConfigureAwait(true);
    }

    // How far a dock is from another one, or null when it does not lie in that direction. What lies straight ahead is nearer than
    // what lies aside.
    private static double? Distance(Rect from, Rect to, AnchorPosition direction)
    {
        var ahead = direction switch
        {
            AnchorPosition.Left => from.Left - to.Right,
            AnchorPosition.Right => to.Left - from.Right,
            AnchorPosition.Top => from.Top - to.Bottom,
            AnchorPosition.Bottom => to.Top - from.Bottom,
            _ => double.NaN,
        };

        // Docks can overlap by a rounded pixel.
        if (double.IsNaN(ahead) || ahead < -1)
        {
            return null;
        }

        var isHorizontal = direction is AnchorPosition.Left or AnchorPosition.Right;
        var aside = isHorizontal
            ? Gap(from.Top, from.Bottom, to.Top, to.Bottom)
            : Gap(from.Left, from.Right, to.Left, to.Right);
        var between = isHorizontal
            ? Math.Abs(from.Top + from.Bottom - to.Top - to.Bottom)
            : Math.Abs(from.Left + from.Right - to.Left - to.Right);
        return Math.Max(0, ahead) + (2 * aside) + (between / 1000);
    }

    private static double Gap(double start, double end, double otherStart, double otherEnd)
        => Math.Max(0, Math.Max(otherStart - end, start - otherEnd));
}
