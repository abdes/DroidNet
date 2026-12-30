// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Mvvm.Generators;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// The view of a docking workspace that lives in a panel.
/// </summary>
[ViewModel(typeof(InnerWorkspaceViewModel))]
public sealed partial class InnerWorkspaceView
{
    /// <summary>
    /// Initializes a new instance of the <see cref="InnerWorkspaceView"/> class.
    /// </summary>
    public InnerWorkspaceView()
    {
        this.InitializeComponent();
    }
}
