// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using System.Text.Json.Serialization;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Aura.Docking;
using DroidNet.Docking.Demo.Controls;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Layouts.GridFlow;
using DroidNet.Docking.Workspace;
using DroidNet.Routing;
using DryIoc;
using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// The ViewModel for the docking workspace.
/// </summary>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel must be public because the 'ViewModel' property in the View is public")]
public sealed partial class WorkspaceViewModel : ObservableObject, IDisposable
{
    private const string InnerId = "a workspace inside";

    private static readonly JsonSerializerOptions LayoutFormat = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,
        Converters = { new JsonStringEnumConverter(JsonNamingPolicy.CamelCase) },
        WriteIndented = true,
    };

    // Beside the application, so that it is there at the next start.
    private static readonly string LayoutFile = Path.Combine(AppContext.BaseDirectory, "docking-layout.json");

    private readonly IResolver resolver;
    private readonly Docker docker;
    private readonly List<string> panelIds = [];
    private bool isDisposed;

    /// <summary>
    /// Initializes a new instance of the <see cref="WorkspaceViewModel"/> class.
    /// </summary>
    /// <param name="resolver">The resolver used to resolve dependencies.</param>
    /// <param name="hosts">Makes the host of the docker.</param>
    /// <param name="dockViewFactory">Makes the views of the docks.</param>
    public WorkspaceViewModel(IResolver resolver, AuraDockingHostFactory hosts, IDockViewFactory dockViewFactory)
    {
        this.resolver = resolver;

        var host = hosts.CreateMainHost(
            () => resolver.Resolve<Window>(Target.Main).AppWindow.Id,
            content => this.WorkspaceContent = content);
        host.WindowFailed += (_, args) => this.Message = args.Exception.Message;

        this.docker = new Docker(host);
        this.InitializeDockingDemo();

        // Nobody has used a panel yet. Later, one that is used elsewhere ends the use of the workspace inside.
        this.docker.Use(dock: null);
        this.docker.DockInUseChanged += (_, _) =>
        {
            if (this.docker.FindDockable(InnerId) is { ViewModel: InnerWorkspaceViewModel inner } panel && panel.Owner != this.docker.DockInUse)
            {
                inner.EndUse();
            }
        };

        var layout = new GridFlowLayout(dockViewFactory);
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
    /// Gets or sets the docks.
    /// </summary>
    [ObservableProperty]
    public partial UIElement? WorkspaceContent { get; set; }

    /// <summary>
    /// Gets or sets what happened last.
    /// </summary>
    [ObservableProperty]
    public partial string Message { get; set; } = string.Empty;

    /// <inheritdoc/>
    public void Dispose()
    {
        if (this.isDisposed)
        {
            return;
        }

        this.docker.Dispose();
        this.isDisposed = true;
    }

    // An older version of the demo can have saved it in another form.
    private static async Task<DockingLayout?> ReadLayoutAsync()
    {
        var text = await File.ReadAllTextAsync(LayoutFile).ConfigureAwait(true);
        try
        {
            return JsonSerializer.Deserialize<DockingLayout>(text, LayoutFormat);
        }
        catch (JsonException)
        {
            return null;
        }
    }

    private void InitializeDockingDemo()
    {
        this.docker.DockDocument();

        var left1 = this.ShowNew("A long left1", AnchorPosition.Left);
        _ = this.ShowNew("Very long title for left 2", AnchorPosition.Bottom, left1);
        this.docker.MinimizeDock(this.ShowNew("left3", AnchorPosition.Left).Owner!);
        _ = this.ShowNew("left4", AnchorPosition.Left);

        _ = this.ShowNew("top1", AnchorPosition.Top);

        var output = this.ShowNew("Output", AnchorPosition.Bottom);
        _ = this.ShowNew("Errors", AnchorPosition.With, output);
        _ = this.ShowNew("History", AnchorPosition.With, output);

        var right1 = this.ShowNew("right1", AnchorPosition.Right);
        _ = this.ShowNew("right2", AnchorPosition.Right, right1);
        _ = this.ShowNew(InnerId, AnchorPosition.Bottom, right1);
    }

    private Dockable ShowNew(string id, AnchorPosition position, IDockable? relativeTo = null)
    {
        this.panelIds.Add(id);
        var panel = this.CreatePanel(id);
        this.docker.ShowAt(panel, position, relativeTo);
        return panel;
    }

    private Dockable CreatePanel(string id)
    {
        var panel = this.docker.CreateDockable<Dockable>(id);
        panel.ViewModel = string.Equals(id, InnerId, StringComparison.Ordinal)
            ? this.resolver.Resolve<InnerWorkspaceViewModel>()
            : this.resolver.Resolve<Func<IDockable, DockableInfoViewModel>>()(panel);
        panel.OnDisposed += (_, _) => (panel.ViewModel as IDisposable)?.Dispose();
        panel.PreferredWidth = new Width(300);
        panel.PreferredHeight = new Height(200);
        return panel;
    }

    [RelayCommand]
    private async Task ShowClosedAsync()
    {
        foreach (var id in this.panelIds.Where(id => this.docker.FindDockable(id) is null).ToList())
        {
            await this.docker.ShowAsync(this.CreatePanel(id)).ConfigureAwait(true);
        }
    }

    [RelayCommand]
    private void PutAllBack() => this.docker.PinFloatingDocks();

    [RelayCommand]
    private async Task SaveAsync()
    {
        var layout = JsonSerializer.Serialize(this.docker.DescribeLayout(), LayoutFormat);
        await File.WriteAllTextAsync(LayoutFile, layout).ConfigureAwait(true);
        this.Message = LayoutFile;
    }

    [RelayCommand]
    private async Task OpenAsync()
    {
        if (!File.Exists(LayoutFile))
        {
            this.Message = "No layout is saved.";
            return;
        }

        if (await ReadLayoutAsync().ConfigureAwait(true) is not { } layout)
        {
            this.Message = $"The layout cannot be read: {LayoutFile}";
        }
        else
        {
            await this.docker.RestoreLayoutAsync(layout, id => this.panelIds.Contains(id, StringComparer.Ordinal) ? this.CreatePanel(id) : null).ConfigureAwait(true);
            this.Message = string.Empty;
        }
    }
}
