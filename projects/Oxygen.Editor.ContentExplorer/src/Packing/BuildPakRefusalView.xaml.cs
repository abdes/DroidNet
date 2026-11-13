// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>Lists the libraries that refuse a pak build, before anything runs.</summary>
[ViewModel(typeof(BuildPakRefusalViewModel))]
public sealed partial class BuildPakRefusalView
{
    /// <summary>Initializes a new instance of the <see cref="BuildPakRefusalView"/> class.</summary>
    public BuildPakRefusalView() => this.InitializeComponent();
}
