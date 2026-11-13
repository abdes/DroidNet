// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>The Build pak dialog: the pak's output and content version, and the library paks it depends on.</summary>
[ViewModel(typeof(BuildPakViewModel))]
public sealed partial class BuildPakView
{
    /// <summary>Initializes a new instance of the <see cref="BuildPakView"/> class.</summary>
    public BuildPakView() => this.InitializeComponent();
}
