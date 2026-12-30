// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Tests.Mocks;

/// <summary>
/// A dummy implementation of <see cref="IDocker" /> for testing.
/// </summary>
[ExcludeFromCodeCoverage]
public partial class DummyDocker : IDocker
{
    private bool isDisposed;

#pragma warning disable CS0067 // Event is never used
    /// <inheritdoc/>
    public event EventHandler<LayoutChangedEventArgs>? LayoutChanged;

    /// <inheritdoc/>
    public event EventHandler<DockingModeChangedEventArgs>? DockingModeChanged;

    /// <inheritdoc/>
    public event EventHandler? DockInUseChanged;

#pragma warning restore CS0067 // Event is never used

    /// <inheritdoc/>
    public IReadOnlyCollection<Dockable> Dockables => [];

    public IDockingHost Host => throw new NotSupportedException();

    public DockingManeuver? Maneuver => null;

    /// <inheritdoc/>
    public IDock? DockInUse => null;

    /// <inheritdoc/>
    public void Use(IDock? dock) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void Dispose()
    {
        this.Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    /// <inheritdoc/>
    public void Dock(IDock dock, Anchor anchor, bool minimized = false) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void DumpWorkspace() => throw new NotSupportedException();

    /// <inheritdoc/>
    public IDockingHost HostOf(IDock dock) => throw new NotSupportedException();

    public void Move(IReadOnlyList<IDockable> panels, Anchor anchor) => throw new NotSupportedException();

    public bool Attach(DragEnd dragEnd) => throw new NotSupportedException();

    public Task<bool> FloatAsync(IReadOnlyList<IDockable> panels) => throw new NotSupportedException();

    public void PinFloatingDocks() => throw new NotSupportedException();

    public void Close(IDockable panel) => throw new NotSupportedException();

    public Task ShowAsync(IDockable panel, Anchor? otherwise = null) => throw new NotSupportedException();

    public DockingLayout DescribeLayout() => throw new NotSupportedException();

    public Task RestoreLayoutAsync(DockingLayout layout, Func<string, IDockable?> create) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void Layout(LayoutEngine layoutEngine) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void MinimizeDock(IDock dock) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void PinDock(IDock dock) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void ResizeDock(IDock dock, Width? width, Height? height) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void CloseDock(IDock dock) => throw new NotSupportedException();

    /// <inheritdoc/>
    public Dockable? FindDockable(string id) => throw new NotSupportedException();

    /// <inheritdoc/>
    public TDock CreateDock<TDock>(params object[] args)
        where TDock : Dock
        => throw new NotSupportedException();

    /// <inheritdoc/>
    public TDockable CreateDockable<TDockable>(string id, params object[] args)
        where TDockable : Dockable
        => throw new NotSupportedException();

    /// <inheritdoc/>
    public void EnterDockingMode(IDock dock) => throw new NotSupportedException();

    /// <inheritdoc/>
    public void LeaveDockingMode() => throw new NotSupportedException();

    protected virtual void Dispose(bool disposing)
    {
        if (this.isDisposed)
        {
            return;
        }

        if (disposing)
        {
            /* Dispose of managed resources */
        }

        /* Dispose of unmanaged resources */
        this.isDisposed = true;
    }
}
