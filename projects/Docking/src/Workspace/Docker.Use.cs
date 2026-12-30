// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking.Workspace;

/// <content>
/// Which dock people work in.
/// </content>
public partial class Docker
{
    /// <inheritdoc/>
    public event EventHandler? DockInUseChanged;

    /// <inheritdoc/>
    public IDock? DockInUse { get; private set; }

    /// <inheritdoc/>
    public void Use(IDock? dock)
    {
        if (this.DockInUse == dock || (dock is not null && dock.Docker != this))
        {
            return;
        }

        this.DockInUse = dock;
        this.DockInUseChanged?.Invoke(this, EventArgs.Empty);
    }

    private void EndUseOf(IDock dock)
    {
        if (this.DockInUse == dock)
        {
            this.Use(dock: null);
        }
    }
}
