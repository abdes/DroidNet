// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Docking.Detail;
using Microsoft.UI.Xaml;
using Windows.Foundation;
using Windows.System;

namespace DroidNet.Docking.Controls;

/// <summary>
/// The ViewModel for a dock panel.
/// </summary>
/// <remarks>
/// The <see cref="DockPanelViewModel"/> class provides the data and commands necessary to manage the state and behavior of a dock panel. It supports operations such as toggling docking mode, minimizing, and closing the dock.
/// </remarks>
public partial class DockPanelViewModel : ObservableRecipient
{
    private readonly IDocker docker;
    private readonly IDock dock;

    // The size that the docker knows. At first it knows none, and any size is another one.
    private double knownWidth = double.PositiveInfinity;
    private double knownHeight = double.PositiveInfinity;

    private DockingManeuver? maneuver;

    /// <summary>
    /// Initializes a new instance of the <see cref="DockPanelViewModel"/> class.
    /// </summary>
    /// <param name="dock">The dock instance to be managed by this ViewModel.</param>
    public DockPanelViewModel(IDock dock)
    {
        Debug.Assert(dock.Docker is not null, "expecting a docked dock to have a valid docker property");

        this.dock = dock;
        this.docker = dock.Docker;
        this.Title = dock.ToString() ?? "EMPTY";
        this.Dockables = dock.Dockables;
        this.ActiveDockable = dock.ActiveDockable;
        this.IsFloating = dock.State == DockingState.Floating;
        this.UpdatePanelCount();
    }

    /// <summary>
    /// Gets or sets the panel that shows.
    /// </summary>
    [ObservableProperty]
    public partial IDockable? ActiveDockable { get; set; }

    /// <summary>
    /// Gets or sets the name of the dock, which tells it from the others when somebody looks for a fault.
    /// </summary>
    [ObservableProperty]
    public partial string Title { get; set; }

    /// <summary>
    /// Gets or sets a value indicating whether panels are moved, from this dock or from another one.
    /// </summary>
    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(ToggleDockingModeCommand))]
    [NotifyCanExecuteChangedFor(nameof(ToggleMovingAllCommand))]
    [NotifyCanExecuteChangedFor(nameof(MinimizeCommand))]
    [NotifyCanExecuteChangedFor(nameof(PutBackCommand))]
    [NotifyCanExecuteChangedFor(nameof(CloseCommand))]
    [NotifyCanExecuteChangedFor(nameof(CloseAllCommand))]
    public partial bool IsInDockingMode { get; set; }

    /// <summary>
    /// Gets or sets a value indicating whether the panels that are moved are those of this dock.
    /// </summary>
    [ObservableProperty]
    [NotifyCanExecuteChangedFor(nameof(ToggleDockingModeCommand))]
    [NotifyCanExecuteChangedFor(nameof(ToggleMovingAllCommand))]
    public partial bool IsBeingDocked { get; set; }

    /// <summary>
    /// Gets the collection of dockables in the dock.
    /// </summary>
    public ReadOnlyObservableCollection<IDockable> Dockables { get; }

    /// <summary>
    /// Gets a value indicating whether another host than the main one shows the dock. A dock floats as long as it exists, or
    /// never.
    /// </summary>
    public bool IsFloating { get; }

    /// <summary>
    /// Gets a value indicating whether the dock is in its place, and not floating.
    /// </summary>
    public bool IsInPlace => !this.IsFloating;

    /// <summary>
    /// Gets a value indicating whether this is the dock that people work in.
    /// </summary>
    [ObservableProperty]
    public partial bool IsInUse { get; private set; }

    /// <summary>
    /// Gets a value indicating whether there is more than one panel in the dock.
    /// </summary>
    [ObservableProperty]
    public partial bool HasSeveral { get; private set; }

    /// <summary>
    /// Gets the text of the box that moves all the tabs.
    /// </summary>
    [ObservableProperty]
    public partial string AllTabsText { get; private set; } = string.Empty;

    /// <summary>
    /// Gets or sets a value indicating whether all the tabs of this dock are moved, and not only the one that shows.
    /// </summary>
    [ObservableProperty]
    public partial bool MovesAll { get; set; }

    /// <summary>
    /// Gets a value indicating whether all the tabs of this dock are being moved.
    /// </summary>
    [ObservableProperty]
    public partial bool IsMovingAll { get; private set; }

    /// <summary>
    /// Gets a value indicating whether the dock offers the edges of the main host, because its panels are moved.
    /// </summary>
    [ObservableProperty]
    public partial bool OffersEdges { get; private set; }

    /// <summary>
    /// Gets a value indicating whether the dock offers its sides, because it is aimed at.
    /// </summary>
    [ObservableProperty]
    public partial bool OffersSides { get; private set; }

    /// <summary>
    /// Gets a value indicating whether the panels of this floating dock are moved. The choices are in the main host.
    /// </summary>
    [ObservableProperty]
    public partial bool IsMovedFromFloating { get; private set; }

    /// <summary>
    /// Gets a value indicating whether the keys of the maneuver are for the view of this dock.
    /// </summary>
    [ObservableProperty]
    public partial bool TakesKeys { get; private set; }

    /// <summary>
    /// Makes the tabs of the dock, which are those of its host.
    /// </summary>
    /// <returns>The tabs.</returns>
    public UIElement CreateTabs() => this.docker.HostOf(this.dock).CreateTabs(this.dock);

    /// <summary>
    /// Makes this dock the one that offers its choices, while panels are moved.
    /// </summary>
    public void Aim()
    {
        if (this.maneuver is { } current && !this.IsFloating)
        {
            current.Aimed = this.dock;
        }
    }

    /// <summary>
    /// Lets the arrow keys aim at this dock, while panels are moved. A floating dock is no target.
    /// </summary>
    /// <param name="bounds">Tells where the dock is in its window.</param>
    public void OfferTarget(Func<Rect> bounds)
    {
        if (!this.IsFloating)
        {
            this.maneuver?.OfferTarget(this.dock, bounds);
        }
    }

    /// <summary>
    /// Does what a shortcut means in the dock that is in use.
    /// </summary>
    /// <param name="key">The key.</param>
    /// <param name="modifiers">The keys that are held with it.</param>
    /// <returns><see langword="true"/> when it means something here.</returns>
    public bool HandleShortcut(VirtualKey key, VirtualKeyModifiers modifiers)
    {
        if (this.IsInDockingMode)
        {
            return false;
        }

        switch (key, modifiers)
        {
            case (VirtualKey.PageDown, VirtualKeyModifiers.Control):
                return this.ShowNeighbor(1);
            case (VirtualKey.PageUp, VirtualKeyModifiers.Control):
                return this.ShowNeighbor(-1);
            case (VirtualKey.Enter, VirtualKeyModifiers.Menu):
                return this.FloatOrPutBack();
            case (VirtualKey.Enter, VirtualKeyModifiers.Menu | VirtualKeyModifiers.Shift) when this.IsFloating:
                this.docker.PinFloatingDocks();
                return true;
            case (VirtualKey.Escape, VirtualKeyModifiers.Shift) when this.CanClose():
                this.Close();
                return true;
            default:
                return false;
        }
    }

    /// <summary>
    /// Does what a key means while panels are moved.
    /// </summary>
    /// <param name="key">The key.</param>
    /// <returns><see langword="true"/> when it means something.</returns>
    public bool HandleManeuverKey(VirtualKey key)
    {
        if (this.maneuver is not { } current)
        {
            return false;
        }

        AnchorPosition? aim = key switch
        {
            VirtualKey.Left => AnchorPosition.Left,
            VirtualKey.Right => AnchorPosition.Right,
            VirtualKey.Up => AnchorPosition.Top,
            VirtualKey.Down => AnchorPosition.Bottom,
            _ => null,
        };
        AnchorPosition? choice = key switch
        {
            VirtualKey.H => AnchorPosition.Left,
            VirtualKey.J => AnchorPosition.Bottom,
            VirtualKey.K => AnchorPosition.Top,
            VirtualKey.L => AnchorPosition.Right,
            VirtualKey.O => AnchorPosition.With,
            _ => null,
        };

        if (aim is { } direction)
        {
            current.AimTowards(direction);
        }
        else if (choice is { } position)
        {
            current.Choose(position);
        }
        else if (key == VirtualKey.F)
        {
            _ = current.FloatAsync();
        }
        else if (key == VirtualKey.T)
        {
            current.MovesAll = !current.MovesAll && current.Source.Dockables.Count > 1;
        }
        else if (key == VirtualKey.Escape)
        {
            this.docker.LeaveDockingMode();
        }
        else
        {
            return false;
        }

        return true;
    }

    /// <summary>
    /// Tells the docker the size that the dock has on the screen.
    /// </summary>
    /// <param name="newSize">The size.</param>
    public void OnSizeChanged(Size newSize)
    {
        // Docks have whole pixels, and a part of one is no other size.
        var isWidthNew = Math.Abs(newSize.Width - this.knownWidth) > 0.5;
        var isHeightNew = Math.Abs(newSize.Height - this.knownHeight) > 0.5;
        if (isWidthNew)
        {
            this.knownWidth = newSize.Width;
        }

        if (isHeightNew)
        {
            this.knownHeight = newSize.Height;
        }

        if (isWidthNew || isHeightNew)
        {
            this.docker.ResizeDock(
                this.dock,
                isWidthNew ? new Width(newSize.Width) : null,
                isHeightNew ? new Height(newSize.Height) : null);
        }
    }

    /// <inheritdoc/>
    protected override void OnActivated()
    {
        base.OnActivated();

        this.dock.PropertyChanged += this.OnDockPropertyChanged;
        ((INotifyCollectionChanged)this.Dockables).CollectionChanged += this.OnDockablesChanged;
        this.UpdatePanelCount();
        this.ActiveDockable = this.dock.ActiveDockable;

        // Listen for the docker's docking maneuvers to participate in them.
        this.docker.DockingModeChanged += this.OnDockingModeChanged;
        this.FollowManeuver();

        this.docker.DockInUseChanged += this.OnDockInUseChanged;
        this.IsInUse = this.docker.DockInUse == this.dock;
    }

    /// <inheritdoc/>
    protected override void OnDeactivated()
    {
        this.dock.PropertyChanged -= this.OnDockPropertyChanged;
        ((INotifyCollectionChanged)this.Dockables).CollectionChanged -= this.OnDockablesChanged;
        this.docker.DockingModeChanged -= this.OnDockingModeChanged;

        this.docker.DockInUseChanged -= this.OnDockInUseChanged;

        // Nobody tells this dock when the maneuver ends.
        this.LeaveDockingMode();
        base.OnDeactivated();
    }

    private static AnchorPosition AnchorPositionFromString(string position) => Enum.TryParse<AnchorPosition>(position, ignoreCase: true, out var result)
            ? result
            : throw new ArgumentException($"invalid anchor position for root docking `{position}`", nameof(position));

    partial void OnMovesAllChanged(bool value)
    {
        if (this.IsBeingDocked && this.maneuver is { } current)
        {
            current.MovesAll = value;
        }
    }

    partial void OnActiveDockableChanged(IDockable? value)
    {
        if (value is not null && value.Owner == this.dock && !value.IsActive)
        {
            value.AsDockable().IsActive = true;
        }
    }

    // After the last tab comes the first one.
    private bool ShowNeighbor(int step)
    {
        if (!this.HasSeveral || this.dock.ActiveDockable is not { } shown)
        {
            return false;
        }

        var count = this.Dockables.Count;
        _ = this.docker.ShowAsync(this.Dockables[(this.Dockables.IndexOf(shown) + step + count) % count]);
        return true;
    }

    private bool FloatOrPutBack()
    {
        if (this.IsFloating)
        {
            this.docker.PinDock(this.dock);
            return true;
        }

        if (!this.docker.Host.CanCreateHost || !this.dock.CanClose || this.dock.ActiveDockable is not { } shown)
        {
            return false;
        }

        _ = this.docker.FloatAsync(new[] { shown });
        return true;
    }

    private void OnDockPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(IDock.ActiveDockable) or null or "")
        {
            this.ActiveDockable = this.dock.ActiveDockable;
        }
    }

    /// <summary>
    /// Toggles the docking mode.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanToggleDockingMode))]
    private void ToggleDockingMode()
    {
        if (this.IsInDockingMode)
        {
            this.docker.LeaveDockingMode();
        }
        else
        {
            this.docker.EnterDockingMode(this.dock);
        }
    }

    /// <summary>
    /// Starts to move all the tabs at once, as if their box had been checked. It ends a move that goes on, as
    /// <see cref="ToggleDockingMode"/> does.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanToggleDockingMode))]
    private void ToggleMovingAll()
    {
        this.ToggleDockingMode();
        this.MovesAll = this.IsBeingDocked && this.HasSeveral;
    }

    /// <summary>
    /// Moves the panels to the chosen place: a side of this dock, or an edge when this is the dock they come from.
    /// </summary>
    /// <param name="anchorPosition">The name of the <see cref="AnchorPosition"/>.</param>
    [RelayCommand]
    private void Choose(string anchorPosition)
    {
        if (this.maneuver is { } current)
        {
            current.Aimed = this.dock;
            current.Choose(AnchorPositionFromString(anchorPosition));
        }
    }

    /// <summary>
    /// Sends the panels of a floating dock back to their places.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanMinimize))]
    private void PutBack() => this.docker.PinDock(this.dock);

    private void OnDockInUseChanged(object? sender, EventArgs args) => this.IsInUse = this.docker.DockInUse == this.dock;

    private void OnDockingModeChanged(object? sender, DockingModeChangedEventArgs args) => this.FollowManeuver();

    private void FollowManeuver()
    {
        this.LeaveDockingMode();
        if (this.docker.Maneuver is { } current)
        {
            this.EnterDockingMode(current);
        }
    }

    private void LeaveDockingMode()
    {
        if (this.maneuver is { } previous)
        {
            previous.PropertyChanged -= this.OnManeuverPropertyChanged;
            previous.WithdrawTarget(this.dock);
        }

        this.maneuver = null;
        this.IsBeingDocked = false;
        this.IsInDockingMode = false;
        this.MovesAll = false;
        this.UpdateOffers();
    }

    private void EnterDockingMode(DockingManeuver current)
    {
        this.maneuver = current;
        current.PropertyChanged += this.OnManeuverPropertyChanged;
        this.IsBeingDocked = current.Source == this.dock; // set this property before IsInDockingMode
        this.IsInDockingMode = true;
        this.UpdateOffers();
    }

    private void OnManeuverPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        this.MovesAll = this.IsBeingDocked && this.maneuver?.MovesAll == true;
        this.UpdateOffers();
    }

    private void UpdateOffers()
    {
        var isSourceFloating = this.maneuver?.Source.State == DockingState.Floating;
        var isAimed = this.maneuver?.Aimed == this.dock;

        this.OffersEdges = this.IsBeingDocked && !this.IsFloating;
        this.OffersSides = isAimed && !this.IsBeingDocked && !this.IsFloating;
        this.IsMovedFromFloating = this.IsBeingDocked && this.IsFloating;
        this.IsMovingAll = this.IsBeingDocked && this.MovesAll;

        // The dock that is moved is there all the time, so it takes the keys of its window. When that is another window, the dock
        // that is aimed at takes them in this one.
        this.TakesKeys = this.IsBeingDocked || (isSourceFloating && isAimed);
    }

    private void OnDockablesChanged(object? sender, NotifyCollectionChangedEventArgs args) => this.UpdatePanelCount();

    private void UpdatePanelCount()
    {
        this.HasSeveral = this.Dockables.Count > 1;
        this.AllTabsText = string.Create(CultureInfo.CurrentCulture, $"All {this.Dockables.Count} tabs");
    }

    private bool CanToggleDockingMode() => !this.IsInDockingMode || this.IsBeingDocked;

    /// <summary>
    /// Minimizes the dock.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanMinimize))]
    private void Minimize() => this.docker.MinimizeDock(this.dock);

    private bool CanMinimize() => !this.IsInDockingMode;

    /// <summary>
    /// Closes the panel that shows. The others stay, and its place is kept.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanClose))]
    private void Close()
    {
        if (this.dock.ActiveDockable is { } shown)
        {
            this.docker.Close(shown);
        }
    }

    /// <summary>
    /// Closes all the panels of the dock. Their places are kept.
    /// </summary>
    [RelayCommand(CanExecute = nameof(CanClose))]
    private void CloseAll() => this.docker.CloseDock(this.dock);

    private bool CanClose() => !this.IsInDockingMode && this.dock.CanClose;
}
