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
using DroidNet.Storage;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Documents;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Editor.Shell.Layout;
using Oxygen.Editor.Shell.Unit.Tests.Documents;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Unit.Tests.Layout;

/// <summary>A workspace has the layout of its active document, as it was left, and can be brought back to its first one.</summary>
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

    private static readonly WorkspacePreset MaterialPreset = new("material", [new PresetPanel("files", AnchorPosition.Bottom) { Height = 200 }]);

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
    public async Task Activate_ADocumentOfAnotherKind_ShowsTheLayoutOfThatKind()
    {
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);

        await window.ActivateAsync("material").ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(MaterialPreset.CreateLayout());
        _ = window.Url.Should().EndWith(")?layout=material");
        _ = window.Docker.FindDockable("tree").Should().BeNull("it shows nothing of a material");
    }

    [TestMethod]
    [DataRow("scene")]
    [DataRow("other")]
    [DataRow(null)]
    public async Task Activate_WithoutAnotherLayout_ChangesNothing(string? kind)
    {
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);
        var url = window.Url = string.Empty;

        await window.ActivateAsync(kind).ConfigureAwait(true);

        _ = window.Url.Should().Be(url, "the workspace has the layout already, or there is no document");
        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(Preset.CreateLayout());
    }

    [TestMethod]
    public async Task Activate_BackAndForth_KeepsWhatWasChangedInEachLayout()
    {
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);
        window.Docker.Move((IDockable[])[window.Docker.FindDockable("log")!], new AnchorLeft());
        var scene = window.Docker.DescribeLayout();
        await window.ActivateAsync("material").ConfigureAwait(true);
        window.Docker.MinimizeDock(window.Docker.FindDockable("files")!.Owner!);
        var material = window.Docker.DescribeLayout();

        await window.ActivateAsync("scene").ConfigureAwait(true);
        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(scene);

        await window.ActivateAsync("material").ConfigureAwait(true);
        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(material);
    }

    [TestMethod]
    public async Task Activate_WhileTheLayoutChanges_EndsWithThatOfTheLastDocument()
    {
        using var window = new Window(this.store);
        await window.Layouts.OpenAsync("scene").ConfigureAwait(true);
        var scene = await window.OpenAsync("scene").ConfigureAwait(true);
        var material = await window.OpenAsync("material").ConfigureAwait(true);
        var ready = new TaskCompletionSource();
        window.Ready = ready.Task;

        window.Activate(material);
        window.Activate(scene);
        ready.SetResult();
        await window.Layouts.Following.ConfigureAwait(true);

        _ = window.Docker.DescribeLayout().Should().BeEquivalentTo(Preset.CreateLayout());
        _ = window.Url.Should().EndWith(")?layout=scene");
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

        private readonly Dictionary<string, string> layouts = new(StringComparer.Ordinal);

        // The layout of scenes.
        public string? Json
        {
            get => this.Find(SceneKey);
            set => this.layouts[SceneKey] = value!;
        }

        private static string SceneKey => WorkspaceLayouts.KeyOf("scene").Name;

        public static string Write(WorkspaceLayouts.KeptLayout layout) => JsonSerializer.Serialize(layout, Options);

        public WorkspaceLayouts.KeptLayout? Read(string? key = null)
            => this.Find(key ?? SceneKey) is { } json ? JsonSerializer.Deserialize<WorkspaceLayouts.KeptLayout>(json, Options) : null;

        public void Save(string key, WorkspaceLayouts.KeptLayout layout) => this.layouts[key] = Write(layout);

        private string? Find(string key) => this.layouts.GetValueOrDefault(key);
    }

    // A workspace window, whose router makes the panels of its routes.
    private sealed partial class Window : IDisposable
    {
        public static readonly Guid Project = Guid.Parse("a1000000-0000-0000-0000-000000000001");

        private readonly PanelRoutes panelRoutes;
        private readonly Notes.MemoryStore files = new();
        private readonly OpenDocuments documents;
        private readonly Mock<IDocumentArea> area = new();

        public Window(Store store)
        {
            this.documents = new OpenDocuments(
                (IDocumentKind[])[new Notes.NoteKind("scene", ".scene"), new Notes.NoteKind("material", ".material"), new Notes.NoteKind("other", ".other")],
                this.files);
            var settings = new Mock<IEditorSettingsManager>();
            _ = settings.Setup(value => value.LoadSettingAsync(It.IsAny<SettingKey<WorkspaceLayouts.KeptLayout>>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Returns((SettingKey<WorkspaceLayouts.KeptLayout> key, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => Task.FromResult(store.Read(key.Name)));
            _ = settings.Setup(value => value.SaveSettingAsync(It.IsAny<SettingKey<WorkspaceLayouts.KeptLayout>>(), It.IsAny<WorkspaceLayouts.KeptLayout>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Callback((SettingKey<WorkspaceLayouts.KeptLayout> key, WorkspaceLayouts.KeptLayout layout, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => store.Save(key.Name, layout))
                .Returns(Task.CompletedTask);
            this.States = new KeptStates(settings.Object);

            var router = new Mock<IRouter>();
            _ = router.Setup(value => value.NavigateAsync(It.IsAny<string>(), It.IsAny<FullNavigation?>()))
                .Callback((string url, FullNavigation? options) =>
                {
                    this.Url = url;
                    foreach (var id in PanelRoute.Matches(url).Select(static route => route.Groups["id"].Value))
                    {
                        // As the workspace does, a panel that is open stays.
                        _ = this.Docker.FindDockable(id) ?? this.Docker.CreateDockable<Dockable>(id);
                    }
                })
                .Returns(() => this.Ready);
            _ = router.Setup(value => value.NavigateAsync(It.IsAny<IList<RouteChangeItem>>(), It.IsAny<PartialNavigation>()))
                .Callback((IList<RouteChangeItem> changes, PartialNavigation options) => _ = this.Docker.CreateDockable<Dockable>(changes.Single().Outlet.Name))
                .Returns(Task.CompletedTask);
            var context = Mock.Of<INavigationContext>(value => value.State == Mock.Of<IRouterState>(state => state.RootNode == Mock.Of<IActiveRoute>(route => route.Children == new List<IActiveRoute>())));
            this.panelRoutes = new PanelRoutes(router.Object, context, this.Docker);

            var results = new Mock<IOperationResultPublisher>();
            _ = results.Setup(value => value.Publish(It.IsAny<OperationResult>())).Callback<OperationResult>(this.Published.Add);
            this.Layouts = new WorkspaceLayouts(
                new WorkspaceLayoutContext(SettingContext.Project("P"), Project, "renderer:dx", (WorkspacePreset[])[Preset, MaterialPreset]),
                this.Docker,
                this.panelRoutes,
                new ContributionRegistry([.. Preset.Panels.Select(static panel => new PanelDescriptor(panel.Id, panel.Id, typeof(object)))], []),
                this.area.Object,
                new DocumentEditors(this.documents, this.documents.Kinds.Select(static kind => new DocumentEditorDescriptor(kind, static _ => new object()) { Layout = string.Equals(kind.Name, "other", StringComparison.Ordinal) ? null : kind.Name })),
                this.States,
                Mock.Of<ICommandService>(commands => commands.Register(It.IsAny<ICommandHandler>()) == Mock.Of<IDisposable>()),
                results.Object);
        }

        public Docker Docker { get; } = new(new FixedDockingHost(static _ => { }));

        public KeptStates States { get; }

        public WorkspaceLayouts Layouts { get; }

        public List<OperationResult> Published { get; } = [];

        public string Url { get; set; } = string.Empty;

        // What a navigation waits for.
        public Task Ready { get; set; } = Task.CompletedTask;

        [GeneratedRegex("//(?<id>[a-z]+):", RegexOptions.ExplicitCapture, matchTimeoutMilliseconds: 1000)]
        private static partial Regex PanelRoute { get; }

        // Makes a document of a kind the active one, or none, and waits for its layout.
        public async Task ActivateAsync(string? kind)
        {
            this.Activate(kind is null ? null : await this.OpenAsync(kind).ConfigureAwait(true));
            await this.Layouts.Following.ConfigureAwait(true);
        }

        public void Activate(Document? document)
        {
            _ = this.area.SetupGet(static value => value.ActiveDocument).Returns(document);
            this.area.Raise(static value => value.ActiveDocumentChanged += null, EventArgs.Empty);
        }

        public async Task<Document> OpenAsync(string kind)
        {
            var path = FileSystemPath.From(Path.Combine(Path.GetTempPath(), "layouts", "a." + kind));
            _ = await this.files.WriteAsync(path.FullPath, new byte[] { 1 }, FileVersion.Missing).ConfigureAwait(true);
            var opened = await this.documents.OpenAsync(new DocumentFile(path, AssetPath.Parse("/Content/a." + kind)), CancellationToken.None).ConfigureAwait(true);
            return opened.Document ?? throw new InvalidOperationException(opened.Problem);
        }

        public void Dispose()
        {
            this.Layouts.Dispose();
            this.documents.Dispose();
            this.panelRoutes.Dispose();
            this.Docker.Dispose();
        }
    }
}
