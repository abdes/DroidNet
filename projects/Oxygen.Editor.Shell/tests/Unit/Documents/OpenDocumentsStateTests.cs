// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text;
using System.Text.Json;
using AwesomeAssertions;
using DroidNet.Aura;
using DroidNet.Aura.Windowing;
using DroidNet.Storage;
using Microsoft.UI;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Documents;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Unit.Tests.Documents;

/// <summary>A project opens with the documents that were open when it closed, where they were.</summary>
[TestClass]
public sealed partial class OpenDocumentsStateTests
{
    private const string OnTheRight = "on the right display";

    private readonly Notes.MemoryStore files = new();
    private readonly Store store = new();

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public async Task OpenAsync_ForTheFirstTime_OpensNothing()
    {
        using var project = new Project(this.files, this.store);

        _ = (await project.State.OpenAsync(project.Workspace).ConfigureAwait(true)).Should().BeFalse("the default scene opens then");

        _ = project.Documents.Documents.Should().BeEmpty();
        _ = project.Published.Should().BeEmpty();
    }

    [TestMethod]
    public async Task OpenAsync_AfterAClose_BringsTheDocumentsBackInOrder()
    {
        using (var before = await this.OpenProjectAsync("One", "Two", "Three").ConfigureAwait(true))
        {
            before.Tabs.MoveDocument(Project.WorkspaceId, before.IdOf("Three"), 0);
            _ = await before.Workspace.ShowAsync(before.Find("One")).ConfigureAwait(true);
            await before.CloseAsync().ConfigureAwait(true);
        }

        using var after = new Project(this.files, this.store);

        _ = (await after.State.OpenAsync(after.Workspace).ConfigureAwait(true)).Should().BeTrue();

        _ = after.TitlesIn(Project.WorkspaceId).Should().Equal("Three", "One", "Two");
        _ = after.Workspace.ActiveDocument.Should().BeSameAs(after.Find("One"));
    }

    /// <summary>Only the active document is selected, so the others do not change the layout or the active editor on the way.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task OpenAsync_WithSeveralDocuments_SelectsOnlyTheActiveOne()
    {
        using (var before = await this.OpenProjectAsync("One", "Two", "Three").ConfigureAwait(true))
        {
            await before.CloseAsync().ConfigureAwait(true);
        }

        using var after = new Project(this.files, this.store);
        var activated = new List<Document?>();
        after.Workspace.ActiveDocumentChanged += (_, _) => activated.Add(after.Workspace.ActiveDocument);

        _ = await after.State.OpenAsync(after.Workspace).ConfigureAwait(true);

        _ = activated.Should().Equal(after.Find("Three"));
    }

    [TestMethod]
    public async Task OpenAsync_WithADocumentInItsOwnWindow_OpensTheWindowWhereItWas()
    {
        using (var before = await this.OpenProjectAsync("One", "Two", "Three").ConfigureAwait(true))
        {
            await before.TearOutAsync("Two", OnTheRight).ConfigureAwait(true);
            _ = await before.Workspace.ShowAsync(before.Find("One")).ConfigureAwait(true);
            await before.CloseAsync().ConfigureAwait(true);
        }

        using var after = new Project(this.files, this.store);

        _ = await after.State.OpenAsync(after.Workspace).ConfigureAwait(true);

        _ = after.TitlesIn(Project.WorkspaceId).Should().Equal("One", "Three");
        _ = after.Workspace.ActiveDocument.Should().BeSameAs(after.Find("One"));
        var window = after.DocumentWindows.Should().ContainSingle().Subject;
        _ = window.Placement.Should().Be(OnTheRight);
        _ = after.TitlesIn(window.Id).Should().Equal("Two");
        _ = after.Tabs.GetActiveDocumentId(window.Id).Should().Be(after.IdOf("Two"));
    }

    [TestMethod]
    public async Task OpenAsync_WithFilesThatAreGone_NamesThemOnceAndOpensTheOthers()
    {
        using (var before = await this.OpenProjectAsync("One", "Two", "Three").ConfigureAwait(true))
        {
            await before.TearOutAsync("Two", OnTheRight).ConfigureAwait(true);
            await before.CloseAsync().ConfigureAwait(true);
        }

        this.files.Delete(Notes.PathOf("Two").FullPath);
        this.files.Delete(Notes.PathOf("Three").FullPath);
        using (var after = new Project(this.files, this.store))
        {
            _ = (await after.State.OpenAsync(after.Workspace).ConfigureAwait(true)).Should().BeTrue();

            _ = after.TitlesIn(Project.WorkspaceId).Should().Equal("One");
            _ = after.DocumentWindows.Should().BeEmpty("a window without a document does not open");
            var result = after.Published.Should().ContainSingle().Subject;
            _ = result.Diagnostics.Select(static diagnostic => diagnostic.Code).Should().Equal(OpenDocumentsState.NotOpened, OpenDocumentsState.NotOpened);
            await after.CloseAsync().ConfigureAwait(true);
        }

        using var later = new Project(this.files, this.store);
        _ = await later.State.OpenAsync(later.Workspace).ConfigureAwait(true);
        _ = later.Published.Should().BeEmpty();
    }

    [TestMethod]
    public async Task KeepThrough_ACloseThatIsCancelled_GoesOnKeeping()
    {
        using (var before = await this.OpenProjectAsync("One", "Two").ConfigureAwait(true))
        {
            using (var close = await before.Tabs.PrepareCloseAllWindowsAsync().ConfigureAwait(true))
            {
                before.State.KeepThrough(close!).Dispose();
            }

            _ = await before.Workspace.CloseAsync(before.Find("One")).ConfigureAwait(true);
            await before.States.FlushAsync().ConfigureAwait(true);
        }

        using var after = new Project(this.files, this.store);
        _ = await after.State.OpenAsync(after.Workspace).ConfigureAwait(true);

        _ = after.TitlesIn(Project.WorkspaceId).Should().Equal("Two");
    }

    /// <summary>A project that closes while its engine still starts has not opened its documents yet.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task KeepThrough_BeforeTheDocumentsCameBack_LosesNothing()
    {
        using (var before = await this.OpenProjectAsync("One", "Two").ConfigureAwait(true))
        {
            await before.CloseAsync().ConfigureAwait(true);
        }

        using (var early = new Project(this.files, this.store))
        {
            await early.CloseAsync().ConfigureAwait(true);
        }

        using var after = new Project(this.files, this.store);
        _ = await after.State.OpenAsync(after.Workspace).ConfigureAwait(true);

        _ = after.TitlesIn(Project.WorkspaceId).Should().Equal("One", "Two");
    }

    [TestMethod]
    public async Task OpenAsync_WithARecordThatCannotBeUsed_TellsItAndOpensNothing()
    {
        this.store.Save(new OpenDocumentsState.KeptDocuments(Project.Id, OpenDocumentsState.CurrentVersion, [new(Placement: null, ["not a path"], Active: null)]));
        using var project = new Project(this.files, this.store);

        _ = (await project.State.OpenAsync(project.Workspace).ConfigureAwait(true)).Should().BeFalse();

        _ = project.Published.Should().ContainSingle().Which.Diagnostics.Should().ContainSingle().Which.Code.Should().Be(OpenDocumentsState.NotRestored);
    }

    // A project that is open, with the documents that somebody opened in it.
    private async Task<Project> OpenProjectAsync(params string[] notes)
    {
        var project = new Project(this.files, this.store);
        _ = await project.State.OpenAsync(project.Workspace).ConfigureAwait(true);
        foreach (var note in notes)
        {
            _ = await this.files.WriteAsync(Notes.PathOf(note).FullPath, Encoding.UTF8.GetBytes(note), FileVersion.Missing, this.TestContext.CancellationToken).ConfigureAwait(true);
            _ = (await project.Workspace.OpenAsync(Notes.AssetOf(note), this.TestContext.CancellationToken).ConfigureAwait(true)).Succeeded.Should().BeTrue();
        }

        return project;
    }

    // What the editor keeps, as the text that it stores.
    private sealed class Store
    {
        private string? json;

        public void Save(OpenDocumentsState.KeptDocuments value) => this.json = JsonSerializer.Serialize(value);

        public OpenDocumentsState.KeptDocuments? Read() => this.json is null ? null : JsonSerializer.Deserialize<OpenDocumentsState.KeptDocuments>(this.json);
    }

    // A session of a project, with a workspace window and the windows that documents have for themselves.
    private sealed partial class Project : IDocumentWindows, IDisposable
    {
        public static readonly Guid Id = Guid.Parse("a1000000-0000-0000-0000-000000000001");
        public static readonly WindowId WorkspaceId = new(1);

        private readonly List<IManagedWindow> open = [WindowOf(WorkspaceId, new WindowCategory("workspace"))];
        private readonly List<DocumentArea> areas = [];
        private readonly DocumentEditors editors;

        public Project(Notes.MemoryStore files, Store store)
        {
            var kind = new Notes.NoteKind();
            this.Documents = new OpenDocuments([kind], files);
            this.editors = new DocumentEditors(this.Documents, [new DocumentEditorDescriptor(kind, static _ => new object())]);
            this.Workspace = this.CreateArea(WorkspaceId);

            var settings = new Mock<IEditorSettingsManager>();
            _ = settings.Setup(value => value.LoadSettingAsync(OpenDocumentsState.Key, It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Returns(() => Task.FromResult(store.Read()));
            _ = settings.Setup(value => value.SaveSettingAsync(OpenDocumentsState.Key, It.IsAny<OpenDocumentsState.KeptDocuments>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Callback((SettingKey<OpenDocumentsState.KeptDocuments> _, OpenDocumentsState.KeptDocuments value, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => store.Save(value))
                .Returns(Task.CompletedTask);
            this.States = new KeptStates(settings.Object);

            var windows = new Mock<IWindowManagerService>();
            _ = windows.SetupGet(value => value.OpenWindows).Returns(() => [.. this.open]);
            _ = windows.Setup(value => value.GetWindowPlacementString(It.IsAny<WindowId>())).Returns((WindowId id) => this.DocumentWindows.Find(window => window.Id == id).Placement);
            var results = new Mock<IOperationResultPublisher>();
            _ = results.Setup(value => value.Publish(It.IsAny<OperationResult>())).Callback((OperationResult result) => this.Published.Add(result));
            this.State = new OpenDocumentsState(this.Tabs, windows.Object, this, this.States, results.Object, SettingContext.Project("notes"), Id);
        }

        public DocumentTabs Tabs { get; } = Shell.Unit.Tests.Documents.Tabs.New();

        public OpenDocuments Documents { get; }

        public DocumentArea Workspace { get; }

        public KeptStates States { get; }

        public OpenDocumentsState State { get; }

        public List<(WindowId Id, string Placement)> DocumentWindows { get; } = [];

        public List<OperationResult> Published { get; } = [];

        public Document Find(string note) => this.Documents.Documents.Single(document => document.File.Path == Notes.PathOf(note));

        public DroidNet.Documents.DocumentId IdOf(string note) => this.Find(note).Id;

        public IEnumerable<string> TitlesIn(WindowId window)
            => this.Tabs.GetOpenDocuments(window).OfType<DocumentTab>().Select(static tab => Path.GetFileNameWithoutExtension(tab.Document.File.Path.Name));

        public Task<WindowId?> OpenAsync(string placement)
        {
            var id = new WindowId((ulong)this.open.Count + 1);
            this.open.Add(WindowOf(id, WindowCategory.Document));
            this.DocumentWindows.Add((id, placement));
            _ = this.CreateArea(id);
            return Task.FromResult<WindowId?>(id);
        }

        // As a drag does that drops a tab outside of every window.
        public async Task TearOutAsync(string note, string placement)
        {
            var tab = await this.Tabs.DetachDocumentAsync(WorkspaceId, this.IdOf(note)).ConfigureAwait(true);
            var window = await this.OpenAsync(placement).ConfigureAwait(true);
            _ = await this.Tabs.AttachDocumentAsync(window!.Value, tab!).ConfigureAwait(true);
        }

        // As the last workspace window does.
        public async Task CloseAsync()
        {
            var prepared = await this.Tabs.PrepareCloseAllWindowsAsync().ConfigureAwait(true);
            using var close = this.State.KeepThrough(prepared!);
            _ = (await close.CommitAsync().ConfigureAwait(true)).Should().BeTrue();
            await this.States.FlushAsync().ConfigureAwait(true);
        }

        public void Dispose()
        {
            this.State.Dispose();
            this.areas.ForEach(static area => area.Dispose());
            this.Documents.Dispose();
        }

        private static IManagedWindow WindowOf(WindowId id, WindowCategory category)
            => Mock.Of<IManagedWindow>(window => window.Id == id && window.Category == category);

        private DocumentArea CreateArea(WindowId window)
        {
            var area = new DocumentArea(
                this.Tabs, this.Documents, this.editors, Mock.Of<IDocumentService>(), new Notes.NoteLocations(), Mock.Of<IOperationResultPublisher>(), window, static _ => { });
            this.areas.Add(area);
            return area;
        }
    }
}
