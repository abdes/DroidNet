// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Workspace;

/// <summary>
/// Tells that the engine or the project's content is unavailable, at the top of the workspace, and offers to bring it back.
/// </summary>
public sealed partial class ContentFailureBanner : UserControl
{
    /// <summary>Identifies the <see cref="ViewModel"/> dependency property.</summary>
    public static readonly DependencyProperty ViewModelProperty = DependencyProperty.Register(
        nameof(ViewModel),
        typeof(WorkspaceViewModel),
        typeof(ContentFailureBanner),
        new PropertyMetadata(defaultValue: null));

    private readonly MenuFlyout failureActions;

    /// <summary>
    /// Initializes a new instance of the <see cref="ContentFailureBanner"/> class.
    /// </summary>
    public ContentFailureBanner()
    {
        var showOutput = new MenuFlyoutItem { Text = "Show output" };
        showOutput.Click += (_, _) => this.ViewModel?.ShowOutputCommand.Execute(parameter: null);
        this.failureActions = new MenuFlyout { Items = { showOutput } };

        this.InitializeComponent();
    }

    /// <summary>Gets or sets the workspace that the banner tells about.</summary>
    public WorkspaceViewModel? ViewModel
    {
        get => (WorkspaceViewModel?)this.GetValue(ViewModelProperty);
        set => this.SetValue(ViewModelProperty, value);
    }

    // The output explains a failure. An engine that was told to stop leaves nothing to look up.
    private MenuFlyout? MoreActionsFor(InfoBarSeverity severity)
        => severity is InfoBarSeverity.Informational ? null : this.failureActions;
}
