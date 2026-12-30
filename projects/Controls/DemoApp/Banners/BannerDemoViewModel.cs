// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;

namespace DroidNet.Controls.Demo.Banners;

/// <summary>
/// ViewModel for the <see cref="BannerDemoView"/>.
/// </summary>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel must be public")]
public partial class BannerDemoViewModel : ObservableObject
{
    /// <summary>
    /// Gets or sets what was chosen last.
    /// </summary>
    [ObservableProperty]
    public partial string LastChoice { get; set; } = "Nothing chosen yet";

    [RelayCommand]
    private void Choose(string choice) => this.LastChoice = choice;

    [RelayCommand]
    private void ChooseAction() => this.LastChoice = "The recommended action";
}
