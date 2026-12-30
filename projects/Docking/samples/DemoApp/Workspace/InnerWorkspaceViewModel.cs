// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Demo.Controls;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Layouts.GridFlow;
using DroidNet.Docking.Workspace;
using DryIoc;
using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// A whole docking workspace that lives in one panel of another one.
/// </summary>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel must be public because the 'ViewModel' property in the View is public")]
public sealed partial class InnerWorkspaceViewModel : IDisposable
{
    private readonly PanelDockingHost host = new();
    private readonly Docker docker;

    /// <summary>
    /// Initializes a new instance of the <see cref="InnerWorkspaceViewModel"/> class.
    /// </summary>
    /// <param name="resolver">The resolver used to resolve dependencies.</param>
    /// <param name="dockViewFactory">Makes the views of the docks.</param>
    public InnerWorkspaceViewModel(IResolver resolver, IDockViewFactory dockViewFactory)
    {
        this.docker = new Docker(this.host);
        var layout = new GridFlowLayout(dockViewFactory);

        this.docker.DockDocument();
        _ = this.docker.ShowAsync(this.CreatePanel(resolver, "inner left"));
        var colors = this.CreatePanel(resolver, "inner colors");
        this.docker.ShowAt(colors, AnchorPosition.Bottom);
        this.docker.ShowAt(this.CreatePanel(resolver, "inner fonts"), AnchorPosition.With, colors);

        this.docker.Use(dock: null);

        this.docker.Layout(layout);
        this.docker.LayoutChanged += (_, args) =>
        {
            if (args.Reason is LayoutChangeReason.Docking)
            {
                this.docker.Layout(layout);
            }
        };
    }

    /// <summary>
    /// Gets the element with the docks.
    /// </summary>
    public UIElement Content => this.host.View;

    /// <summary>
    /// Tells that people work elsewhere now.
    /// </summary>
    public void EndUse() => this.docker.Use(dock: null);

    /// <inheritdoc/>
    public void Dispose() => this.docker.Dispose();

    private Dockable CreatePanel(IResolver resolver, string id)
    {
        var panel = this.docker.CreateDockable<Dockable>(id);
        panel.ViewModel = resolver.Resolve<Func<IDockable, DockableInfoViewModel>>()(panel);
        panel.PreferredWidth = new Width(160);
        panel.PreferredHeight = new Height(120);
        return panel;
    }
}
