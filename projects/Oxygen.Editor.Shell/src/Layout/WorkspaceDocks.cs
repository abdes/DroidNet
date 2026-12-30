// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using DroidNet.Aura.Docking;
using DroidNet.Docking;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>The place of a workspace window's docks: the window itself, and the windows of the panels that float.</summary>
public sealed partial class WorkspaceDocks : ObservableObject
{
    /// <summary>The code of the diagnostic for a panel that cannot float, because no window can be made for it.</summary>
    public const string FloatFailed = DiagnosticCodes.WorkspacePrefix + "FLOAT_FAILED";

    private readonly IOperationResultPublisher operationResults;

    /// <summary>Initializes a new instance of the <see cref="WorkspaceDocks"/> class.</summary>
    /// <param name="hosts">Makes the host of the docker.</param>
    /// <param name="window">The workspace window, which owns those of the floating panels.</param>
    /// <param name="operationResults">Tells the user when a panel cannot float.</param>
    public WorkspaceDocks(AuraDockingHostFactory hosts, WindowId window, IOperationResultPublisher operationResults)
    {
        ArgumentNullException.ThrowIfNull(hosts);
        this.operationResults = operationResults;

        var host = hosts.CreateMainHost(() => window, content => this.Content = content);
        host.WindowFailed += (_, args) => this.PublishFailure(args.Exception);
        this.Host = host;
    }

    /// <summary>Gets the host that the window's docker shows its docks in.</summary>
    public IDockingHost Host { get; }

    /// <summary>Gets the docks, once they are laid out.</summary>
    [ObservableProperty]
    public partial UIElement? Content { get; private set; }

    private void PublishFailure(Exception failure)
        => WorkspaceFailures.Publish(
            this.operationResults,
            WorkspaceOperationKinds.FloatPanel,
            DiagnosticSeverity.Error,
            FloatFailed,
            "The panel cannot float",
            "No window could be made for the panel. It stays where it was.",
            failure);
}
