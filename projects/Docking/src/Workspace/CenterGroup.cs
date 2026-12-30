// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Workspace;

/// <summary>
/// A <see cref="DockGroup" /> intended to be used for the <see cref="CenterDock" /> and can be configured to stretch to fill all
/// the available space.
/// </summary>
/// <param name="docker">The <see cref="IDocker" /> managing this group.</param>
internal sealed partial class CenterGroup(IDocker docker)
    : DockGroup(docker, DockGroupOrientation.Horizontal), IDisposable
{
    private bool disposed;

    /// <inheritdoc/>
    public override bool StretchToFill
    {
        get => true;
        internal set => throw new InvalidOperationException($"a {nameof(CenterGroup)} always stretches to fill");
    }

    /// <inheritdoc/>
    public override string ToString() => "\u25cb " + base.ToString();

    /// <inheritdoc/>
    public void Dispose()
    {
        if (this.disposed)
        {
            return;
        }

        this.ClearDocks();

        this.disposed = true;
        GC.SuppressFinalize(this);
    }

    /// <inheritdoc />
    /// <remarks>The <see cref="CenterGroup" /> owns docks added to it, and will be responsible for their disposal.</remarks>
    internal override void AddDock(IDock dock)
    {
        base.AddDock(dock);
        dock.AsDock().Group = this;
    }

    /// <inheritdoc />
    internal override void AddDock(IDock dock, Anchor anchor) => this.AddDock(dock);

    /// <summary>Removes, and <b>disposes of</b>, all docks in this <see cref="CenterGroup" />.</summary>
    protected override void ClearDocks()
    {
        foreach (var dock in this.Docks)
        {
            dock.Dispose();
        }

        base.ClearDocks();
    }
}
