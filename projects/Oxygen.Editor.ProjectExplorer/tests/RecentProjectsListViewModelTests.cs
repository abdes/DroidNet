// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.WinUI.Collections;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.ProjectExplorer.Controls;
using Oxygen.Editor.ProjectExplorer.Projects;

namespace Oxygen.Editor.ProjectExplorer.Tests;

/// <summary>The list of recent projects is as the user left it.</summary>
[TestClass]
public sealed class RecentProjectsListViewModelTests
{
    /// <summary>The order and the widths are there at the next start; without them, the project used last is first.</summary>
    [TestMethod]
    public async Task NextStart_HasTheOrderAndTheWidths()
    {
        var settings = new InMemoryEditorSettings();
        var states = new KeptStates(settings);
        var list = CreateList(states);
        await list.Loading.ConfigureAwait(false);
        _ = OrderOf(list).Should().Be((typeof(ProjectItemWithThumbnail.ByLastUsedOnComparer), SortDirection.Descending));
        list.ToggleSortByNameCommand.Execute(parameter: null);
        list.ToggleSortByNameCommand.Execute(parameter: null);
        list.NameColumnWidth = 260;
        await states.FlushAsync().ConfigureAwait(false);

        var next = CreateList(new KeptStates(settings));
        await next.Loading.ConfigureAwait(false);

        _ = OrderOf(next).Should().Be((typeof(ProjectItemWithThumbnail.ByNameComparer), SortDirection.Descending));
        _ = next.NameColumnWidth.Should().Be(260);
    }

    private static RecentProjectsListViewModel CreateList(KeptStates states) => new(Mock.Of<IProjectExplorerService>(), "ms-appx:///Icon.png", states);

    private static (Type Comparer, SortDirection Direction) OrderOf(RecentProjectsListViewModel list)
    {
        var order = list.ItemsView.SortDescriptions.Should().ContainSingle().Subject;
        return (order.Comparer.GetType(), order.Direction);
    }
}
