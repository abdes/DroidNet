// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// A floating dock in a <see cref="DockingLayout"/>. When all its panels are closed, its host is gone, and comes back with the first
/// one that is shown again.
/// </summary>
/// <param name="Panels">Its panels in the order of the tabs, those that were closed in it included.</param>
/// <param name="Shown">The identifier of the panel that shows, or <see langword="null"/> when all are closed.</param>
/// <param name="Host">Where its host is, in the host's own words.</param>
public sealed record FloatingPanels(IReadOnlyList<PanelPlace> Panels, string? Shown, string? Host)
{
    /// <summary>
    /// Gets a value indicating whether any of the panels is open, so that there is a host.
    /// </summary>
    internal bool ShowsAny => this.Panels.Any(panel => panel.Away is null);
}
