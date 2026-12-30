// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using System.Text.RegularExpressions;
using AwesomeAssertions;
using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Workspace;
using DroidNet.Routing;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Layout;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Unit.Tests.Layout;

/// <summary>A workspace opens with its panels as they were, and can be brought back to its first layout.</summary>
[TestClass]
public sealed partial class WorkspaceLayoutsTests
{
    private static readonly WorkspacePreset Preset = new(
        "scene",
        [
            new PresetPanel("tree", AnchorPosition.Right) { Width = 350 },
            new PresetPanel("files", AnchorPosition.Bottom) { Height = 200 },
            new PresetPanel("log", AnchorPosition.With) { Of = "files" },
        ]);

    private readonly Store store = new();

    [TestMethod]
    public async Task Open_ForTheFirstTime_ShowsThePreset()
    {
        using var window = new Window(this.store);

        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(Preset.CreateLayout());
        _ = window.Url.Should().StartWith("/(renderer:dx//").And.EndWith(")?layout=scene");
    }

    [TestMethod]
    public async Task Open_KeepsNothingUntilSomebodyChangesTheLayout()
    {
        using var window = new Window(this.store);

        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);
        await window.States.FlushAsync().ConfigureAwait(true);

        _ = this.store.Json.Should().BeNull();
    }

    [TestMethod]
    public async Task Open_AfterChanges_ShowsThePanelsAsTheyWere()
    {
        using var before = new Window(this.store);
        await before.Layouts.OpenAsync("scene").ConfigureAwait(true);
        before.Docker.Move((IDockable[])[before.Docker.FindDockable("log")!], new AnchorLeft());
        before.Docker.MinimizeDock(before.Docker.FindDockable("tree")!.Owner!);
        before.Docker.Close(before.Docker.FindDockable("files")!);
        var arranged = before.Docker.DescribeLayout();
        await before.States.FlushAsync().ConfigureAwait(true);

        using var after = new Window(this.store);
        await after.Layouts.OpenAsync("scene").ConfigureAwait(true);

        _ = after.Docker.DescribeLayout().Should().BeEquivalentTo(arranged);
        _ = after.Url.Should().NotContain("files", "a closed panel has no route");
    }

    [TestMethod]
    public void KeptLayout_WithAFloatingPanel_IsTheSameAfterItWasStored()
    {
        var dock = new DockingPart { Panels = (PanelPlace[])[new("log", PanelAbsence.Floating), new("files")], Shown = "files", Height = "200" };
        var layout = new DockingLayout(
            (DockingEdge[])[new(AnchorPosition.Bottom, dock)],
            (FloatingPanels[])[new((PanelPlace[])[new("log")], "log", "over there")]);

        this.store.Json = Store.Write(new(Window.Project, WorkspaceLayouts.CurrentVersion, layout));

        _ = this.store.Read()!.Layout.Should().BeEquivalentTo(layout);
        _ = layout.CanBeRestored().Should().BeTrue();
    }

    [TestMethod]
    public async Task Open_WithAPanelThatNoLongerExists_ShowsTheOthers()
    {
        this.StoreDock(AnchorPosition.Left, "gone", "log");
        using var window = new Window(this.store);

        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().GetOpenPanels().Should().Equal("log");
        _ = window.Url.Should().NotContain("gone");
    }

    [TestMethod]
    public async Task Show_APanelThatTheLayoutDoesNotKnow_IsWhereThePresetHasIt()
    {
        this.StoreDock(AnchorPosition.Left, "log");
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);
        _ = window.Docker.FindDockable("tree").Should().BeNull("nobody opened it");

        await window.Layouts.ShowAsync(window.Docker.CreateDockable<Dockable>("tree")).ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Edges.Single(static edge => edge.Side is AnchorPosition.Right)
            .Content.Panels!.Single().Id.Should().Be("tree");
    }

    [TestMethod]
    public async Task Open_ALayoutThatContradictsItself_IsToldAndShowsThePreset()
    {
        this.StoreDock(AnchorPosition.Center, "log");
        using var window = new Window(this.store);

        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(Preset.CreateLayout());
        _ = window.Published.Should().ContainSingle().Which.Diagnostics.Should().ContainSingle(static issue => issue.Code == WorkspaceLayouts.NotRestored);
    }

    [TestMethod]
    public async Task ResetLayout_BringsBackThePresetAndKeepsIt()
    {
        this.StoreDock(AnchorPosition.Left, "log");
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);

        await window.Layouts.ExecuteAsync(ShellCommands.ResetLayout.Id).ConfigureAwait(true);
        await window.States.FlushAsync().ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(Preset.CreateLayout());
        _ = this.store.Read()!.Layout.Should().BeEquivalentTo(Preset.CreateLayout());
    }

    private void StoreDock(AnchorPosition side, params string[] panels)
    {
        var dock = new DockingPart { Panels = [.. panels.Select(static id => new PanelPlace(id))], Shown = panels[^1] };
        this.store.Json = Store.Write(new(Window.Project, WorkspaceLayouts.CurrentVersion, new DockingLayout((DockingEdge[])[new(side, dock)], [])));
    }

    // The database, which has a layout as JSON.
    private sealed class Store
    {
        private static readonly JsonSerializerOptions Options = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };

        public string? Json { get; set; }

        public static string Write(WorkspaceLayouts.KeptLayout layout) => JsonSerializer.Serialize(layout, Options);

        public WorkspaceLayouts.KeptLayout? Read() => this.Json is null ? null : JsonSerializer.Deserialize<WorkspaceLayouts.KeptLayout>(this.Json, Options);
    }

    // A workspace window, whose router makes the panels of its routes.
    private sealed partial class Window : IDisposable
    {
        public static readonly Guid Project = Guid.Parse("a1000000-0000-0000-0000-000000000001");

        private readonly PanelRoutes panelRoutes;

        public Window(Store store)
        {
            var settings = new Mock<IEditorSettingsManager>();
            _ = settings.Setup(value => value.LoadSettingAsync(It.IsAny<SettingKey<WorkspaceLayouts.KeptLayout>>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Returns(() => Task.FromResult(store.Read()));
            _ = settings.Setup(value => value.SaveSettingAsync(It.IsAny<SettingKey<WorkspaceLayouts.KeptLayout>>(), It.IsAny<WorkspaceLayouts.KeptLayout>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Callback((SettingKey<WorkspaceLayouts.KeptLayout> _, WorkspaceLayouts.KeptLayout layout, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => store.Json = Store.Write(layout))
                .Returns(Task.CompletedTask);
            this.States = new KeptStates(settings.Object);

            var router = new Mock<IRouter>();
            _ = router.Setup(value => value.NavigateAsync(It.IsAny<string>(), It.IsAny<FullNavigation?>()))
                .Callback((string url, FullNavigation? options) =>
                {
                    this.Url = url;
                    foreach (var id in PanelRoute.Matches(url).Select(static route => route.Groups["id"].Value))
                    {
                        _ = this.Docker.CreateDockable<Dockable>(id);
                    }
                })
                .Returns(Task.CompletedTask);
            _ = router.Setup(value => value.NavigateAsync(It.IsAny<IList<RouteChangeItem>>(), It.IsAny<PartialNavigation>()))
                .Callback((IList<RouteChangeItem> changes, PartialNavigation options) => _ = this.Docker.CreateDockable<Dockable>(changes.Single().Outlet.Name))
                .Returns(Task.CompletedTask);
            var context = Mock.Of<INavigationContext>(value => value.State == Mock.Of<IRouterState>(state => state.RootNode == Mock.Of<IActiveRoute>(route => route.Children == new List<IActiveRoute>())));
            this.panelRoutes = new PanelRoutes(router.Object, context, this.Docker);

            var results = new Mock<IOperationResultPublisher>();
            _ = results.Setup(value => value.Publish(It.IsAny<OperationResult>())).Callback<OperationResult>(this.Published.Add);
            this.Layouts = new WorkspaceLayouts(
                new WorkspaceLayoutContext(SettingContext.Project("P"), Project, "renderer:dx", (WorkspacePreset[])[Preset]),
                router.Object,
                this.Docker,
                this.panelRoutes,
                new ContributionRegistry([.. Preset.Panels.Select(static panel => new PanelDescriptor(panel.Id, panel.Id, typeof(object)))], []),
                this.States,
                Mock.Of<ICommandService>(commands => commands.Register(It.IsAny<ICommandHandler>()) == Mock.Of<IDisposable>()),
                results.Object);
        }

        public Docker Docker { get; } = new(new FixedDockingHost(static _ => { }));

        public KeptStates States { get; }

        public WorkspaceLayouts Layouts { get; }

        public List<OperationResult> Published { get; } = [];

        public string Url { get; private set; } = string.Empty;

        [GeneratedRegex("//(?<id>[a-z]+):", RegexOptions.ExplicitCapture, matchTimeoutMilliseconds: 1000)]
        private static partial Regex PanelRoute { get; }

        public void Dispose()
        {
            this.Layouts.Dispose();
            this.panelRoutes.Dispose();
            this.Docker.Dispose();
        }
    }
}
