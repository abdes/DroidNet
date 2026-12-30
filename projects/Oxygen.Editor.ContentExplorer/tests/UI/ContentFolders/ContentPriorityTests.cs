// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.WinUI;
using DroidNet.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.ContentExplorer.Panes.ContentFolders;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Core;
using Testably.Abstractions;

namespace Oxygen.Editor.ContentExplorer.UI.Tests.ContentFolders;

[TestClass]
internal sealed class ContentPriorityTests : DroidNet.Tests.VisualUserInterfaceTests
{
    public TestContext TestContext { get; set; } = null!;

    /// <summary>The highest source comes first, move actions preserve selection, and the committed order is the inverse display order.</summary>
    /// <param name="light">Whether to render the light theme.</param>
    /// <returns>The asynchronous priority-control regression.</returns>
    [TestMethod]
    [DataRow(false)]
    [DataRow(true)]
    public Task ContentPriorityControlsPreserveSelectionAndExplainTheOrder(bool light) => EnqueueAsync(async () =>
    {
        var directory = Directory.CreateTempSubdirectory("Oxygen-PriorityControls-");
        try
        {
            var first = FileSystemPath.From(Directory.CreateDirectory(Path.Combine(directory.FullName, "First")).FullName);
            var second = FileSystemPath.From(Directory.CreateDirectory(Path.Combine(directory.FullName, "Second")).FullName);
            await File.WriteAllBytesAsync(first.Combine("container.index.bin").FullPath, Oxygen.Managed.Assets.Testing.CookedLibraryFixture.LooseIndex("/First/Materials/Red.omat"), this.TestContext.CancellationToken).ConfigureAwait(true);
            await File.WriteAllBytesAsync(second.Combine("container.index.bin").FullPath, Oxygen.Managed.Assets.Testing.CookedLibraryFixture.LooseIndex("/Second/Materials/Red.omat"), this.TestContext.CancellationToken).ConfigureAwait(true);
            var project = TestProject.Create(
                new RealFileSystem(),
                directory.FullName,
                [new ProjectMount("Content", MountKind.Source, "Content"), new("First", MountKind.Cooked, "First"), new("Second", MountKind.Cooked, "Second")]).Context with
            {
                Name = "Priority",
            };
            var model = new ContentPriorityViewModel(project);
            var view = new ContentPriorityView
            {
                ViewModel = model,
            };
            var root = new Grid
            {
                Width = 440,
                Height = 280,
                RequestedTheme = light ? ElementTheme.Light : ElementTheme.Dark,
            };
            root.Children.Add(view);
            await LoadTestContentAsync(root).ConfigureAwait(true);
            await WaitForRenderAsync().ConfigureAwait(true);
            _ = model.Sources.Select(static item => item.Name).Should().Equal("Project output", "Second", "First");
            var toolbar = view.FindDescendant<ToolBar>()!;
            _ = toolbar.OverflowButtonVisibility.Should().Be(Visibility.Collapsed);
            _ = ToolTipService.GetToolTip(toolbar.PrimaryItems.OfType<ToolBarButton>().First()).Should().Be("Increase priority");
            var list = view.FindDescendant<ListView>()!;
            list.SelectedIndex = 1;
            var selected = model.SelectedSource;
            model.IncreasePriorityCommand.Execute(parameter: null);
            await WaitForRenderAsync().ConfigureAwait(true);
            _ = model.SelectedSource.Should().BeSameAs(selected);
            _ = list.SelectedItem.Should().BeSameAs(selected);
            _ = model.GetMountOrder().Select(static source => source.Name).Should().Equal("First", null, "Second");
            _ = model.IncreasePriorityCommand.CanExecute(parameter: null).Should().BeFalse();
        }
        finally
        {
            directory.Delete(recursive: true);
        }
    });
}
