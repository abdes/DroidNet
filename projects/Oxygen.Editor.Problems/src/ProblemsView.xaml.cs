// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Problems;

/// <summary>
/// The Problems panel: a card for each cause, with what fixes it on the card and more about it in place.
/// </summary>
[ViewModel(typeof(ProblemsViewModel))]
public sealed partial class ProblemsView : UserControl
{
    private ProblemsViewModel? observed;

    /// <summary>Initializes a new instance of the <see cref="ProblemsView"/> class.</summary>
    public ProblemsView()
    {
        this.InitializeComponent();
        this.ViewModelChanged += (_, _) => this.Observe(this.ViewModel);
        this.Loaded += (_, _) => this.Observe(this.ViewModel);
        this.Unloaded += (_, _) => this.Observe(model: null);
    }

    private void Observe(ProblemsViewModel? model)
    {
        this.observed?.PropertyChanged -= this.OnViewModelPropertyChanged;
        this.observed = model;
        this.observed?.PropertyChanged += this.OnViewModelPropertyChanged;
        this.ShowRequested();
    }

    private void OnViewModelPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (string.Equals(args.PropertyName, nameof(ProblemsViewModel.Requested), StringComparison.Ordinal))
        {
            this.ShowRequested();
        }
    }

    private void ShowRequested()
    {
        if (this.observed?.Requested is { } row)
        {
            this.ProblemList.ScrollIntoView(row);
        }
    }
}
