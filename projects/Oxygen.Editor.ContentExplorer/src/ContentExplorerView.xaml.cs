// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using DroidNet.Controls;
using DroidNet.Mvvm;
using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace Oxygen.Editor.ContentExplorer;

/// <summary>
/// The View for the Content Explorer UI.
/// </summary>
[ViewModel(typeof(ContentExplorerViewModel))]
public sealed partial class ContentExplorerView : UserControl
{
    /// <summary>
    /// Initializes a new instance of the <see cref="ContentExplorerView"/> class.
    /// </summary>
    public ContentExplorerView()
    {
        this.InitializeComponent();
        this.WhileLoaded(
            () =>
            {
                this.ViewModelChanged += this.OnViewModelChanged;
                this.ViewModel?.Presentation.PropertyChanged += this.OnPresentationChanged;
                this.SyncViewButtons();
            },
            () =>
            {
                this.ViewModelChanged -= this.OnViewModelChanged;
                this.ViewModel?.Presentation.PropertyChanged -= this.OnPresentationChanged;
            });
    }

    /// <summary>Gives the sources pane its width.</summary>
    /// <param name="width">The width the user gave it.</param>
    /// <returns>The width of its column.</returns>
    internal static GridLength SourcesPaneWidth(double width) => new(width);

    /// <summary>Gives the details pane its width when shown and none when hidden.</summary>
    /// <param name="width">The width the user gave it.</param>
    /// <param name="isOpen">Whether the details pane is shown.</param>
    /// <returns>The width of its column.</returns>
    internal static GridLength DetailsPaneWidth(double width, bool isOpen) => new(isOpen ? width : 0);

    /// <summary>Gives the details pane its smallest width when shown and none when hidden.</summary>
    /// <param name="isOpen">Whether the details pane is shown.</param>
    /// <returns>The smallest width of its column.</returns>
    internal static double DetailsMinWidth(bool isOpen) => isOpen ? AssetBrowserPresentation.MinDetailsWidth : 0;

    private void OnViewModelChanged(object? sender, ViewModelChangedEventArgs<ContentExplorerViewModel> args)
    {
        args.OldValue?.Presentation.PropertyChanged -= this.OnPresentationChanged;
        this.ViewModel?.Presentation.PropertyChanged += this.OnPresentationChanged;
        this.SyncViewButtons();
    }

    private void OnPresentationChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (string.Equals(args.PropertyName, nameof(AssetBrowserPresentation.View), StringComparison.Ordinal))
        {
            this.SyncViewButtons();
        }
    }

    // The splitters size the columns of the panes; the widths that the user leaves are kept.
    private void OnSourcesSizeChanged(object sender, SizeChangedEventArgs args)
        => this.ViewModel?.Presentation.SourcesWidth = this.SourcesColumn.ActualWidth;

    private void OnDetailsSizeChanged(object sender, SizeChangedEventArgs args)
    {
        if (this.ViewModel is { Presentation.IsDetailsPaneOpen: true } model && this.DetailsColumn.ActualWidth > 0)
        {
            model.Presentation.DetailsWidth = this.DetailsColumn.ActualWidth;
        }
    }

    // The three view buttons behave as one choice: the current view stays checked when clicked again.
    private async void OnViewButtonClicked(object sender, RoutedEventArgs args)
    {
        if (this.ViewModel is not { } model || sender is not ToggleButton { Tag: string view })
        {
            return;
        }

        this.SyncViewButtons();
        var command = view switch
        {
            "List" => model.SwitchToListViewCommand,
            "Details" => model.SwitchToDetailsViewCommand,
            _ => model.SwitchToTilesViewCommand,
        };
        await command.ExecuteAsync(parameter: null).ConfigureAwait(true);
        this.SyncViewButtons();
    }

    private void SyncViewButtons()
    {
        var view = this.ViewModel?.Presentation.View;
        this.TilesViewButton.IsChecked = view == AssetBrowserView.Tiles;
        this.ListViewButton.IsChecked = view == AssetBrowserView.List;
        this.DetailsViewButton.IsChecked = view == AssetBrowserView.Details;
    }

    private async void BreadcrumbBar_ItemClicked(BreadcrumbBar sender, BreadcrumbBarItemClickedEventArgs args)
    {
        // Get index of clicked item from the BreadcrumbBar
        var items = sender.ItemsSource as System.Collections.IList;
        var index = items?.IndexOf(args.Item) ?? -1;
        if (index >= 0 && this.ViewModel is ContentExplorerViewModel vm)
        {
            await vm.NavigateToBreadcrumbAsync(index).ConfigureAwait(false);
        }
    }
}
