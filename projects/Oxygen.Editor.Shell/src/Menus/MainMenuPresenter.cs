// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Aura.Windowing;
using DroidNet.Controls.Menus;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Shell.Menus;

/// <summary>Fills the main menu of a workspace window from what the features contribute.</summary>
/// <remarks>Its View menu shows each panel, also one that was closed.</remarks>
public sealed partial class MainMenuPresenter
{
    private readonly IPlacementService placement;
    private readonly ILogger logger;

    /// <summary>Initializes a new instance of the <see cref="MainMenuPresenter"/> class, and fills the menu.</summary>
    /// <param name="windows">The open windows, which have their menus.</param>
    /// <param name="window">The workspace window.</param>
    /// <param name="contributions">The panels of the window.</param>
    /// <param name="placement">Shows the panels.</param>
    /// <param name="loggerFactory">The logger factory, if any.</param>
    public MainMenuPresenter(
        IWindowManagerService windows,
        WindowId window,
        ContributionRegistry contributions,
        IPlacementService placement,
        ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(windows);
        ArgumentNullException.ThrowIfNull(contributions);
        this.placement = placement;
        this.logger = loggerFactory?.CreateLogger<MainMenuPresenter>() ?? NullLogger<MainMenuPresenter>.Instance;

        // The style of the window may have no menu.
        windows.GetWindow(window)?.MenuSource?.Items.Add(this.CreateViewMenu(contributions));
    }

    private MenuItemData CreateViewMenu(ContributionRegistry contributions)
        => new()
        {
            Id = "VIEW",
            Text = "View",
            Mnemonic = 'V',
            SubItems = contributions.Panels
                .Where(static panel => panel.Multiplicity is PanelMultiplicity.Unique)
                .Select(panel => new MenuItemData
                {
                    Id = "VIEW." + panel.Id,
                    Text = panel.Title,
                    Command = new AsyncRelayCommand(() => this.ShowAsync(panel)),
                })
                .ToList(),
        };

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A panel that cannot be shown is logged; it must not end the editor.")]
    private async Task ShowAsync(PanelDescriptor panel)
    {
        try
        {
            if (!await this.placement.ShowPanelAsync(panel.Id).ConfigureAwait(true))
            {
                this.LogPanelNotShown(panel.Id);
            }
        }
        catch (Exception exception)
        {
            this.LogPanelNotShown(panel.Id, exception);
        }
    }
}
