// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.ContentExplorer;

/// <summary>
/// Represents the view for displaying assets in the World Editor.
/// </summary>
[ViewModel(typeof(AssetsViewModel))]
public sealed partial class AssetsView
{
    private readonly MenuFlyout historyActions;

    /// <summary>
    /// Initializes a new instance of the <see cref="AssetsView"/> class.
    /// </summary>
    public AssetsView()
    {
        this.historyActions = this.CreateHistoryActions();
        this.InitializeComponent();
    }

    /// <summary>Tells the sort menu which field orders the results.</summary>
    /// <param name="field">The current sort field.</param>
    /// <param name="name">The menu item's field name.</param>
    /// <returns>Whether the item's field is the current one.</returns>
    internal static bool IsSortField(AssetSortField field, string name) => string.Equals(field.ToString(), name, StringComparison.Ordinal);

    /// <summary>Tells the sort menu whether the order is ascending.</summary>
    /// <param name="descending">Whether the order is descending.</param>
    /// <returns>Whether the order is ascending.</returns>
    internal static bool IsAscending(bool descending) => !descending;

    private MenuFlyout? HistoryActionsFor(bool isHistoryAvailable) => isHistoryAvailable ? this.historyActions : null;

    private MenuFlyout CreateHistoryActions()
    {
        var undo = new MenuFlyoutItem { Text = "Undo" };
        undo.Click += (_, _) => this.ViewModel?.UndoRelocationCommand.Execute(parameter: null);
        var redo = new MenuFlyoutItem { Text = "Redo" };
        redo.Click += (_, _) => this.ViewModel?.RedoRelocationCommand.Execute(parameter: null);

        var actions = new MenuFlyout { Items = { undo, redo } };
        actions.Opening += (_, _) =>
        {
            undo.IsEnabled = this.ViewModel?.IsUndoAvailable == true;
            redo.IsEnabled = this.ViewModel?.IsRedoAvailable == true;
            ToolTipService.SetToolTip(undo, this.ViewModel?.UndoToolTip);
            ToolTipService.SetToolTip(redo, this.ViewModel?.RedoToolTip);
        };
        return actions;
    }
}
