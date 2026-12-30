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
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Shell.Menus;

/// <summary>Fills the main menu of a workspace window from what the features contribute.</summary>
/// <remarks>Its View menu shows each panel, also one that was closed, and brings back the first layout.</remarks>
public sealed partial class MainMenuPresenter
{
    private readonly IPlacementService placement;
    private readonly ICommandService commands;
    private readonly ILogger logger;

    /// <summary>Initializes a new instance of the <see cref="MainMenuPresenter"/> class, and fills the menu.</summary>
    /// <param name="windows">The open windows, which have their menus.</param>
    /// <param name="window">The workspace window.</param>
    /// <param name="contributions">The panels of the window.</param>
    /// <param name="placement">Shows the panels.</param>
    /// <param name="commands">Runs the commands of the window.</param>
    /// <param name="loggerFactory">The logger factory, if any.</param>
    public MainMenuPresenter(
        IWindowManagerService windows,
        WindowId window,
        ContributionRegistry contributions,
        IPlacementService placement,
        ICommandService commands,
        ILoggerFactory? loggerFactory = null)
    {
        ArgumentNullException.ThrowIfNull(windows);
        ArgumentNullException.ThrowIfNull(contributions);
        this.placement = placement;
        this.commands = commands;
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
            SubItems =
            (MenuItemData[])[
                .. contributions.Panels
                    .Where(static panel => panel.Multiplicity is PanelMultiplicity.Unique)
                    .Select(panel => new MenuItemData
                    {
                        Id = "VIEW." + panel.Id,
                        Text = panel.Title,
                        Command = new AsyncRelayCommand(() => this.RunAsync(panel.Title, () => this.placement.ShowPanelAsync(panel.Id))),
                    }),
                new MenuItemData { IsSeparator = true },
                new MenuItemData
                {
                    Id = "VIEW.RESETLAYOUT",
                    Text = ShellCommands.ResetLayout.Label,
                    Command = new AsyncRelayCommand(() => this.RunAsync(
                        ShellCommands.ResetLayout.Label,
                        () => this.commands.ExecuteAsync(ShellCommands.ResetLayout.Id, context: null))),
                },
            ],
        };

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "An item that fails is logged; it must not end the editor.")]
    private async Task RunAsync(string item, Func<Task<bool>> run)
    {
        try
        {
            if (!await run().ConfigureAwait(true))
            {
                this.LogItemFailed(item);
            }
        }
        catch (Exception exception)
        {
            this.LogItemFailed(item, exception);
        }
    }
}
