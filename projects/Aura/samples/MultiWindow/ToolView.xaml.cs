// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml.Controls;

namespace DroidNet.Samples.Aura.MultiWindow;

/// <summary>
/// What a tool window of the sample shows.
/// </summary>
[ViewModel(typeof(ToolViewModel))]
public sealed partial class ToolView : UserControl
{
    /// <summary>
    /// Initializes a new instance of the <see cref="ToolView"/> class.
    /// </summary>
    public ToolView()
    {
        this.InitializeComponent();
    }
}
