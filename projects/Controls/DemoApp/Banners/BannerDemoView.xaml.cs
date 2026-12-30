// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;

namespace DroidNet.Controls.Demo.Banners;

/// <summary>
/// Demo page for the <see cref="Banner"/> control.
/// </summary>
[ViewModel(typeof(BannerDemoViewModel))]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "Views that get injected with the ViewModel must be public")]
public sealed partial class BannerDemoView
{
    /// <summary>
    /// Initializes a new instance of the <see cref="BannerDemoView"/> class.
    /// </summary>
    public BannerDemoView()
    {
        this.InitializeComponent();
    }
}
