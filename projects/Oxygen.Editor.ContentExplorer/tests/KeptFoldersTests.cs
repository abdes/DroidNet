// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using AwesomeAssertions;
using DroidNet.Aura.Dialogs;
using DroidNet.Mvvm;
using DroidNet.Mvvm.Converters;
using DroidNet.Routing;
using DroidNet.Storage.Native;
using Moq;
using Oxygen.Editor.ContentExplorer.Panes.ContentFolders;
using Oxygen.Editor.ContentPipeline.Mounting;
using Oxygen.Editor.ContentPipeline.Testing;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Catalog;
using Oxygen.Managed.Core;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ContentExplorer.Tests;

/// <summary>The folders of a project are as the author left them.</summary>
[TestClass]
public sealed class KeptFoldersTests
{
    private static readonly AssetPath Props = AssetPath.Parse("/Content/Props");

    /// <summary>The selected folders are kept for their project, and so is the whole project, which selects none.</summary>
    [TestMethod]
    public async Task Selected_IsKeptForItsProject()
    {
        var settings = new InMemoryEditorSettings();
        using var island = new TestSession(TestProject.Create(new MockFileSystem()).Context);
        using var harbor = new TestSession(TestProject.Create(new MockFileSystem()).Context);
        var states = new KeptStates(settings);
        var folders = new KeptFolders(island, states);
        await folders.EnsureLoadedAsync().ConfigureAwait(false);
        _ = folders.Selected.Should().BeNull("nothing was kept yet");

        folders.KeepSelected([Props]);
        _ = (await StartAsync(island).ConfigureAwait(false)).Selected.Should().Equal(Props);
        _ = (await StartAsync(harbor).ConfigureAwait(false)).Selected.Should().BeNull();
        folders.KeepSelected([]);
        _ = (await StartAsync(island).ConfigureAwait(false)).Selected.Should().BeEmpty();

        async Task<KeptFolders> StartAsync(TestSession session)
        {
            await states.FlushAsync().ConfigureAwait(false);
            var next = new KeptFolders(session, new KeptStates(settings));
            await next.EnsureLoadedAsync().ConfigureAwait(false);
            return next;
        }
    }

    /// <summary>The tree has the folders open and closed as they were, also below a closed one. A deleted folder is left out.</summary>
    [TestMethod]
    public async Task Tree_IsOpenAsTheAuthorLeftIt()
    {
        var project = TestProject.Create(new MockFileSystem());
        var files = project.Context.FileSystem;
        var content = project.WriteFile("/Content/Props/Small/Tiny/Bolt.txt", string.Empty).FullPath;
        var old = files.Path.GetFullPath(files.Path.Combine(content, "../../../../Old"));
        _ = files.Directory.CreateDirectory(files.Path.Combine(old, "Older"));
        using var session = new TestSession(project.Context);
        var settings = new InMemoryEditorSettings();
        var states = new KeptStates(settings);
        using (var first = await OpenTreeAsync(session, states).ConfigureAwait(false))
        {
            await first.ExpandItemAsync(Row(first, "Small")).ConfigureAwait(false);
            await first.CollapseItemAsync(Row(first, "Props")).ConfigureAwait(false);
            await first.CollapseItemAsync(Row(first, "Old")).ConfigureAwait(false);
            await states.FlushAsync().ConfigureAwait(false);
        }

        files.Directory.Delete(old, recursive: true);
        using var next = await OpenTreeAsync(session, new KeptStates(settings)).ConfigureAwait(false);

        _ = next.ShownItems.Select(static item => item.Label).Should().Contain("Props").And.NotContain(["Small", "Old"]);
        await next.ExpandItemAsync(Row(next, "Props")).ConfigureAwait(false);
        _ = Row(next, "Small").IsExpanded.Should().BeTrue();
        _ = next.ShownItems.Select(static item => item.Label).Should().Contain("Tiny");
    }

    private static DroidNet.Controls.ITreeItem Row(ContentFoldersViewModel tree, string label)
        => tree.ShownItems.Single(item => string.Equals(item.Label, label, StringComparison.Ordinal));

    // Nothing here is published or cooked, so nothing needs the UI thread.
    private static async Task<ContentFoldersViewModel> OpenTreeAsync(TestSession session, KeptStates states)
    {
        var tree = new ContentFoldersViewModel(
            session,
            new NativeStorageProvider(session.Context.FileSystem),
            new ContentExplorerState(),
            Mock.Of<IDialogService>(),
            new ViewModelToView(Mock.Of<IViewLocator>()),
            Mock.Of<IContentMountChanges>(),
            new ContentFoldersPane(),
            new FakeCookPublicationReader(session.Context.ProjectId, session.Context.ProjectRoot),
            Mock.Of<IAssetCatalog>(static catalog => catalog.Changes == Observable.Never<AssetChange>()),
            Mock.Of<IAssetFolderSource>(static folders => folders.FolderChanges == Observable.Never<AssetPath>()),
            hostingContext: null!,
            new EngineContentPakFixture(),
            loggerFactory: null,
            keptFolders: new KeptFolders(session, states));
        await tree.OnNavigatedToAsync(Mock.Of<IActiveRoute>(), null!).ConfigureAwait(false);
        return tree;
    }
}
