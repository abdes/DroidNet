// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using Microsoft.UI.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Windows.System;
using Windows.UI.Core;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>The command palette: its line, and the rows under it. The cursor stays in the line.</summary>
public sealed partial class PaletteView : UserControl
{
    // The tooltip of the row that the arrow keys have reached, while they show it.
    private ToolTip? selectedHelp;
    private bool isShowingLine;

    /// <summary>Initializes a new instance of the <see cref="PaletteView"/> class.</summary>
    /// <param name="viewModel">The window's palette.</param>
    public PaletteView(PaletteViewModel viewModel)
    {
        ArgumentNullException.ThrowIfNull(viewModel);
        this.ViewModel = viewModel;
        this.InitializeComponent();
        this.RowList.ContainerContentChanging += OnRowPrepared;
        this.Header.Content = viewModel.CreateHeader();
        this.ViewModel.PropertyChanged += this.OnViewModelPropertyChanged;
        this.Loaded += (_, _) =>
        {
            this.ShowLine();
            this.ShowRows();
            _ = this.LineBox.Focus(FocusState.Programmatic);
        };
        this.Unloaded += (_, _) => this.HideSelectedHelp();
    }

    /// <summary>Gets the window's palette.</summary>
    public PaletteViewModel ViewModel { get; }

    /// <summary>Negates a value, for a binding.</summary>
    /// <param name="value">The value.</param>
    /// <returns>Its negation.</returns>
    public static bool Not(bool value) => !value;

    /// <summary>Runs what a key does in the palette's line.</summary>
    /// <param name="key">The key.</param>
    /// <returns><see langword="true"/> when the palette uses the key.</returns>
    internal bool RunLineKey(VirtualKey key)
    {
        switch (key)
        {
            case VirtualKey.Enter:
                this.ViewModel.Enter();
                return true;
            case VirtualKey.Tab:
                this.ViewModel.Take();
                return true;
            case VirtualKey.Down:
                this.ViewModel.Move(1);
                return true;
            case VirtualKey.Up:
                this.ViewModel.Move(-1);
                return true;
            default:
                return false;
        }
    }

    private static bool IsDown(VirtualKey key)
        => InputKeyboardSource.GetKeyStateForCurrentThread(key).HasFlag(CoreVirtualKeyStates.Down);

    // The arrow keys open the same tooltip as the pointer: WinUI opens only one that is set on an element.
    private static void OnRowPrepared(ListViewBase sender, ContainerContentChangingEventArgs args)
    {
        _ = sender;
        if (args.InRecycleQueue || args.Item is not PaletteRow { Entry: { } entry })
        {
            return;
        }

        AutomationProperties.SetName(args.ItemContainer, entry.Detail.Length > 0 ? $"{entry.Name}, {entry.Detail}" : entry.Name);
        AutomationProperties.SetHelpText(args.ItemContainer, entry.Help);
        ToolTipService.SetToolTip(args.ItemContainer, entry.Help.Length > 0 ? new ToolTip { Content = entry.Help, Placement = PlacementMode.Right } : null);
    }

    // Esc and the key that opened the palette let it go from anywhere in it; the first press may still be held. The other
    // keys belong to the line, and Shift+Tab leaves it for what stands before it.
    private void OnPreviewKeyDown(object sender, KeyRoutedEventArgs args)
    {
        var isPaletteKey = args.Key == VirtualKey.P && IsDown(VirtualKey.Control) && IsDown(VirtualKey.Shift);
        if (args.Key == VirtualKey.Escape || isPaletteKey)
        {
            args.Handled = true;
            if (!args.KeyStatus.WasKeyDown)
            {
                this.ViewModel.Close();
            }

            return;
        }

        if (ReferenceEquals(args.OriginalSource, this.LineBox) && !(args.Key == VirtualKey.Tab && IsDown(VirtualKey.Shift)))
        {
            args.Handled = this.RunLineKey(args.Key);
        }
    }

    private void OnViewModelPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        switch (args.PropertyName)
        {
            case nameof(PaletteViewModel.Line):
                this.ShowLine();
                break;
            case nameof(PaletteViewModel.Rows):
                this.ShowRows();
                break;
            case nameof(PaletteViewModel.SelectedIndex):
                this.ShowSelected();
                break;
            default:
                break;
        }
    }

    private void OnLineTextChanged(object sender, TextChangedEventArgs args) => this.ReadLine();

    private void OnLineSelectionChanged(object sender, RoutedEventArgs args) => this.ReadLine();

    private void ReadLine()
    {
        if (!this.isShowingLine)
        {
            this.ViewModel.Edit(this.LineBox.Text, this.LineBox.SelectionStart + this.LineBox.SelectionLength);
        }
    }

    // Setting the text moves the cursor to its start first, which nobody typed.
    private void ShowLine()
    {
        if (string.Equals(this.LineBox.Text, this.ViewModel.Line, StringComparison.Ordinal))
        {
            return;
        }

        this.isShowingLine = true;
        this.LineBox.Text = this.ViewModel.Line;
        this.LineBox.SelectionStart = this.ViewModel.Cursor;
        this.isShowingLine = false;
    }

    private void ShowRows()
    {
        this.HideSelectedHelp();
        this.RowList.ItemsSource = this.ViewModel.Rows;
        this.RowList.SelectedIndex = this.ViewModel.SelectedIndex;
    }

    private void ShowSelected()
    {
        this.HideSelectedHelp();
        var index = this.ViewModel.SelectedIndex;
        this.RowList.SelectedIndex = index;
        if (index < 0)
        {
            return;
        }

        var row = this.ViewModel.Rows[index];
        this.RowList.ScrollIntoView(row);
        this.RowList.UpdateLayout();
        if (this.RowList.ContainerFromIndex(index) is { } container && ToolTipService.GetToolTip(container) is ToolTip help)
        {
            this.selectedHelp = help;
            help.IsOpen = true;
        }
    }

    private void HideSelectedHelp()
    {
        this.selectedHelp?.IsOpen = false;
        this.selectedHelp = null;
    }

    private void OnRowClick(object sender, ItemClickEventArgs args)
    {
        this.ViewModel.Choose((PaletteRow)args.ClickedItem);
        _ = this.LineBox.Focus(FocusState.Programmatic);
    }
}
