// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using CommunityToolkit.Mvvm.ComponentModel;
using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Detail;

/// <summary>
/// Represents a Dock, which holds a <see cref="Dockable"/>, and must be inside a <see cref="LayoutDockGroup"/>.
/// </summary>
/// <remarks>
/// Dock is an abstract type. Instances of a concrete `Dock` are created by <see cref="IDocker.CreateDock{TDock}" />, which
/// gives each one an ID unique in that docker.
/// <example>
/// <code><![CDATA[
/// var dock = docker.CreateDock<ToolDock>();
/// ]]></code>
/// </example>
/// </remarks>
public abstract partial class Dock : ObservableObject, IDock
{
    private readonly ObservableCollection<IDockable> dockables = [];

    // The identifiers of the panels that have their place here, those that are away included. The panels in
    // `dockables` are among them, in the same order.
    private readonly List<string> places = [];

    private bool isDisposed;
    private Width width = new();
    private Height height = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="Dock"/> class.
    /// </summary>
    protected Dock()
    {
        this.Dockables = new ReadOnlyObservableCollection<IDockable>(this.dockables);
    }

    /// <inheritdoc/>
    public ReadOnlyObservableCollection<IDockable> Dockables { get; }

    /// <inheritdoc/>
    [ObservableProperty]
    public partial IDockable? ActiveDockable { get; private set; }

    /// <inheritdoc/>
    public virtual bool CanMinimize => true;

    /// <inheritdoc/>
    public virtual bool CanClose => true;

    /// <inheritdoc/>
    public Anchor? Anchor
    {
        get;
        internal set
        {
            if (field != value)
            {
                // The old one would still listen to its dockable.
                field?.Dispose();
                field = value;
            }
        }
    }

    /// <inheritdoc/>
    public DockingState State { get; internal set; } = DockingState.Undocked;

    /// <inheritdoc/>
    public DockId Id { get; internal set; }

    /// <inheritdoc/>
    public IDocker? Docker { get; internal set; }

    /// <summary>
    /// Gets a value representing the width of the Dock.
    /// </summary>
    /// <remarks>
    /// Changing the width of a dock will also change its active dockable width.
    /// <para>This operation should only be done via the <see cref="IDocker.ResizeDock"/> method.</para>
    /// </remarks>
    public Width Width
    {
        get
            => this.width;
        internal set
        {
            this.width = value;

            // The size of a floating dock is the one of its host, not one that the panel prefers in its place.
            if (this.State != DockingState.Floating)
            {
                _ = this.ActiveDockable?.PreferredWidth = value;
            }
        }
    }

    /// <summary>
    /// Gets a value representing the height of the Dock.
    /// </summary>
    /// <remarks>
    /// Changing the height of a dock will also change its active dockable height.
    /// <para>This operation should only be done via the <see cref="IDocker.ResizeDock"/> method.</para>
    /// </remarks>
    public Height Height
    {
        get
            => this.height;
        internal set
        {
            this.height = value;

            if (this.State != DockingState.Floating)
            {
                _ = this.ActiveDockable?.PreferredHeight = value;
            }
        }
    }

    /// <summary>
    /// Gets information about the group to which this dock belongs.
    /// </summary>
    public string GroupInfo => this.Group?.ToString() ?? string.Empty;

    /// <summary>
    /// Gets or sets the group to which this dock belongs.
    /// </summary>
    internal DockGroup? Group { get; set; }

    /// <summary>
    /// Gets the identifiers of the panels that have their place in this dock, those that float or are closed included.
    /// </summary>
    internal IReadOnlyList<string> Places => this.places;

    /// <summary>
    /// Gets a value indicating whether all the panels that have their place here are away. Such a dock is not drawn.
    /// </summary>
    internal bool IsAway => this.dockables.Count == 0 && this.places.Count != 0;

    /// <summary>
    /// Gets a value indicating whether the dock takes one more panel.
    /// </summary>
    internal virtual bool AcceptsAnother => true;

    private int ActiveIndex => this.ActiveDockable is null ? -1 : this.dockables.IndexOf(this.ActiveDockable);

    /// <inheritdoc/>
    public virtual void AdoptDockable(IDockable dockable, DockablePlacement position = DockablePlacement.Last)
    {
        var index = position switch
        {
            DockablePlacement.First => 0,
            DockablePlacement.Last => this.dockables.Count,
            DockablePlacement.BeforeActiveItem => int.Max(0, this.ActiveIndex),
            DockablePlacement.AfterActiveItem => this.ActiveIndex + 1,
            _ => throw new InvalidEnumArgumentException(nameof(position), (int)position, typeof(DockablePlacement)),
        };

        this.Insert(dockable.AsDockable(), index);
    }

    /// <inheritdoc/>
    public void DestroyDockable(IDockable dockable)
    {
        this.Remove(dockable.AsDockable(), keepPlace: false);
        dockable.Dispose();
    }

    /// <inheritdoc/>
    public void DisownDockable(IDockable dockable)
    {
        this.Remove(dockable.AsDockable(), keepPlace: false);
        dockable.AsDockable().Owner = null;
    }

    /// <inheritdoc/>
    public void MigrateDockables(IDock destinationDock)
    {
        var destination = destinationDock.AsDock();
        foreach (var dockable in this.dockables.ToList())
        {
            this.Remove(dockable.AsDockable(), keepPlace: false);
            destination.AdoptDockable(dockable);
        }

        // The places of the panels that are away go along.
        destination.places.AddRange(this.places);
        this.places.Clear();
    }

    /// <inheritdoc />
    public void Dispose()
    {
        this.Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    /// <inheritdoc/>
    public override string ToString() => $"{this.Id}";

    /// <summary>
    /// Puts a panel in this dock, and gives it its place here.
    /// </summary>
    /// <param name="panel">The panel, which is in no other dock.</param>
    /// <param name="index">The position among the panels that are in this dock.</param>
    internal void Insert(Dockable panel, int index)
    {
        // A panel has one place, also when it had another one before it was closed. Only floating does not change it.
        if (!this.places.Remove(panel.Id) && this.State != DockingState.Floating)
        {
            (this.Docker as Workspace.Docker)?.ForgetPlace(panel.Id);
        }

        var placeIndex = index < this.dockables.Count ? this.places.IndexOf(this.dockables[index].Id) : this.places.Count;
        this.places.Insert(placeIndex, panel.Id);
        this.Admit(panel, index);
    }

    /// <summary>
    /// Brings a panel back to the place that it has in this dock.
    /// </summary>
    /// <param name="panel">The panel, which is in no other dock.</param>
    internal void Return(Dockable panel)
    {
        var place = this.places.IndexOf(panel.Id);
        Debug.Assert(place != -1, $"the dockable ({panel}) should have its place in me ({this})");
        this.Admit(panel, this.dockables.Count(other => this.places.IndexOf(other.Id) < place));
    }

    /// <summary>
    /// Takes a panel out of this dock without disposing it.
    /// </summary>
    /// <param name="panel">The panel.</param>
    /// <param name="keepPlace">Whether its place stays here, so that it can come back.</param>
    internal void Remove(Dockable panel, bool keepPlace)
    {
        var index = this.dockables.IndexOf(panel);
        Debug.Assert(index != -1, $"dockable to be removed ({panel}) should be managed by me ({this})");

        panel.PropertyChanged -= this.OnDockablePropertyChanged;
        this.dockables.RemoveAt(index);
        if (!keepPlace)
        {
            _ = this.places.Remove(panel.Id);
        }

        panel.IsActive = false;
        if (this.ActiveDockable != panel)
        {
            return;
        }

        if (this.dockables.Count == 0)
        {
            this.ActiveDockable = null;
        }
        else
        {
            this.Activate(this.dockables[int.Min(index, this.dockables.Count - 1)].AsDockable());
        }
    }

    /// <summary>
    /// Changes the position of a panel that is in this dock, and its place with it.
    /// </summary>
    /// <param name="panel">The panel.</param>
    /// <param name="index">The position it has afterwards among the panels that are in this dock.</param>
    internal void Reorder(Dockable panel, int index)
    {
        this.dockables.Move(this.dockables.IndexOf(panel), index);

        _ = this.places.Remove(panel.Id);
        this.places.Insert(
            index + 1 < this.dockables.Count ? this.places.IndexOf(this.dockables[index + 1].Id) : this.places.Count,
            panel.Id);
    }

    /// <summary>
    /// Forgets the place of a panel that is away.
    /// </summary>
    /// <param name="id">The identifier of the panel.</param>
    internal void ForgetPlace(string id) => _ = this.places.Remove(id);

    /// <summary>
    /// Sets the size of this dock, and leaves the sizes that its panels prefer.
    /// </summary>
    /// <param name="newWidth">The width.</param>
    /// <param name="newHeight">The height.</param>
    internal void SetSize(Width newWidth, Height newHeight)
    {
        this.width = newWidth;
        this.height = newHeight;
    }

    /// <summary>
    /// Gives this dock, which has no panel yet, the places of a saved layout.
    /// </summary>
    /// <param name="ids">The identifiers of the panels, in the order of the tabs.</param>
    internal void SetPlaces(IEnumerable<string> ids)
    {
        Debug.Assert(this.dockables.Count == 0, "places can only be given to a dock without panels");
        this.places.Clear();
        this.places.AddRange(ids);
    }

    /// <summary>
    /// Releases the unmanaged resources used by the <see cref="Dock"/> and optionally releases the
    /// managed resources.
    /// </summary>
    /// <param name="disposing">
    /// <see langword="true"/> to release both managed and unmanaged resources; <see langword="false"/>
    /// to release only unmanaged resources.
    /// </param>
    protected virtual void Dispose(bool disposing)
    {
        if (this.isDisposed)
        {
            return;
        }

        if (disposing)
        {
            // Dispose of managed resources
            foreach (var dockable in this.dockables.ToList())
            {
                dockable.AsDockable().PropertyChanged -= this.OnDockablePropertyChanged;
                dockable.Dispose();
            }

            // Reset the anchor only after the dockables are disposed of. Our anchor may be used to
            // anchor the dockables that were anchored relative to our dockables.
            this.Anchor = null;

            this.Group = null;
            this.Docker = null;
        }

        // Dispose of unmanaged resources
        this.isDisposed = true;
    }

    partial void OnActiveDockableChanged(IDockable? value) => (this.Docker as Workspace.Docker)?.OnShownChanged();

    private void Admit(Dockable panel, int index)
    {
        panel.Owner = this;
        this.dockables.Insert(index, panel);

        // Subscribe to changes to the IsActive property of the dockable.
        // Then set the dockable to active.
        panel.PropertyChanged += this.OnDockablePropertyChanged;
        this.Activate(panel);

        // If currently the values of Width or Height are null, use the
        // preferred values from the dockable just added.
        if (this.width.IsNullOrEmpty && !panel.PreferredWidth.IsNullOrEmpty)
        {
            this.width = panel.PreferredWidth;
        }

        if (this.height.IsNullOrEmpty && !panel.PreferredHeight.IsNullOrEmpty)
        {
            this.height = panel.PreferredHeight;
        }
    }

    private void Activate(Dockable panel)
    {
        if (!panel.IsActive)
        {
            // We are subscribed to it, and make it the active one.
            panel.IsActive = true;
            return;
        }

        this.ActiveDockable = panel;
    }

    private void OnDockablePropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (!string.Equals(args.PropertyName, nameof(Dockable.IsActive), StringComparison.Ordinal))
        {
            return;
        }

        var dockable = (Dockable)sender!;

        // We must always have an active dockable. If this is the only
        // dockable we have, force it to stay active.
        if (this.dockables.Count == 1)
        {
            dockable.IsActive = true;
            this.ActiveDockable = dockable;
            return;
        }

        // If the dockable is becoming active, deactivate the current active dockable.
        if (dockable.IsActive)
        {
            var previous = this.ActiveDockable;
            this.ActiveDockable = dockable;
            if (previous != dockable)
            {
                _ = previous?.AsDockable().IsActive = false;
            }
        }

        // If the active dockable is becoming inactive, activate another dockable.
        else if (this.ActiveDockable == dockable)
        {
            var other = this.dockables.First(d => d != dockable);
            other.AsDockable().IsActive = true;
            this.ActiveDockable = other;
        }
    }
}
