// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using DroidNet.Docking.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Data;

namespace DroidNet.Docking.Layouts;

/// <summary>
/// A host that only docks: its tabs switch between panels and cannot be dragged, and nothing floats.
/// </summary>
/// <param name="show">Shows a content in the control that the application has for it.</param>
public sealed class FixedDockingHost(Action<UIElement> show) : IDockingHost
{
    /// <inheritdoc/>
    /// <remarks>It never occurs, because nothing can be dragged.</remarks>
    public event EventHandler<DragEndedEventArgs>? DragEnded
    {
        add { }
        remove { }
    }

    /// <inheritdoc/>
    /// <remarks>It never occurs, because the application closes what this host is shown in.</remarks>
    public event EventHandler? Closed
    {
        add { }
        remove { }
    }

    /// <inheritdoc/>
    /// <remarks>It has no other place.</remarks>
    public event EventHandler? PlacementChanged
    {
        add { }
        remove { }
    }

    /// <summary>
    /// Gets the converter that makes the icon of a panel's tab, or <see langword="null"/> for the same icon on all.
    /// </summary>
    public IValueConverter? IconConverter { get; init; }

    /// <inheritdoc/>
    public IDockingHost? Main => null;

    /// <inheritdoc/>
    public bool CanCreateHost => false;

    /// <inheritdoc/>
    public string? Placement => null;

    /// <inheritdoc/>
    public void Show(UIElement content) => show(content);

    /// <inheritdoc/>
    public UIElement CreateTabs(IDock dock)
    {
        ArgumentNullException.ThrowIfNull(dock);

        var tabs = new DockableTabsBar { Dockables = dock.Dockables };
        if (this.IconConverter is not null)
        {
            tabs.IconConverter = this.IconConverter;
        }

        ShowActive();
        dock.PropertyChanged += OnDockPropertyChanged;
        _ = tabs.RegisterPropertyChangedCallback(DockableTabsBar.ActiveDockableProperty, (_, _) => OnTabChosen());
        return tabs;

        void ShowActive() => tabs.SetValue(DockableTabsBar.ActiveDockableProperty, dock.ActiveDockable);

        void OnDockPropertyChanged(object? sender, PropertyChangedEventArgs args)
        {
            if (args.PropertyName is nameof(IDock.ActiveDockable) or null or "")
            {
                ShowActive();
            }
        }

        void OnTabChosen()
        {
            if (tabs.GetValue(DockableTabsBar.ActiveDockableProperty) is IDockable chosen && chosen.Owner == dock)
            {
                _ = dock.Docker?.ShowAsync(chosen);
            }
        }
    }

    /// <inheritdoc/>
    public Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true) => Task.FromResult<IDockingHost?>(null);

    /// <inheritdoc/>
    public Task MoveToAsync(string placement) => Task.CompletedTask;

    /// <inheritdoc/>
    public void Close()
    {
    }
}
