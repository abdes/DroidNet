// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Workspace;
using Oxygen.Editor.Shell.Layout;

namespace Oxygen.Editor.Shell.Unit.Tests.Layout;

/// <summary>A preset says where a panel stands at first, also when the panels around it are closed.</summary>
[TestClass]
public sealed class WorkspacePresetTests : IDisposable
{
    private static readonly WorkspacePreset Preset = new(
        "test",
        [
            new PresetPanel("tree", AnchorPosition.Right) { Width = 350 },
            new PresetPanel("files", AnchorPosition.Bottom) { Height = 200 },
            new PresetPanel("details", AnchorPosition.Bottom) { Of = "tree" },
            new PresetPanel("log", AnchorPosition.With) { Of = "files" },
            new PresetPanel("problems", AnchorPosition.With) { Of = "files" },
            new PresetPanel("notes", AnchorPosition.Left) { Minimized = true },
        ]);

    private readonly Docker docker = new(new FixedDockingHost(static _ => { }));

    [TestCleanup]
    public void Dispose() => this.docker.Dispose();

    [TestMethod]
    public void CreateLayout_HasEachPanelInItsPlace()
    {
        var layout = Preset.CreateLayout();

        _ = layout.GetOpenPanels().Should().BeEquivalentTo("tree", "files", "details", "log", "problems", "notes");
        _ = SideOf(layout, "details").Should().Be(AnchorPosition.Right);
        _ = SideOf(layout, "problems").Should().Be(AnchorPosition.Bottom);
        _ = layout.Edges.Single(static edge => edge.Side is AnchorPosition.Left).Content.Minimized.Should().BeTrue();
    }

    [TestMethod]
    public async Task Show_WhenItsNeighbourIsClosed_JoinsTheOtherTabs()
    {
        await this.ShowAsync("log").ConfigureAwait(true);

        await this.ShowAsync("problems").ConfigureAwait(true);

        _ = this.docker.FindDockable("problems")!.Owner.Should().BeSameAs(this.docker.FindDockable("log")!.Owner);
    }

    [TestMethod]
    [DataRow("details", AnchorPosition.Right)]
    [DataRow("log", AnchorPosition.Bottom)]
    public async Task Show_WithoutANeighbour_StandsWhereTheNeighbourWould(string id, AnchorPosition side)
    {
        await this.ShowAsync(id).ConfigureAwait(true);

        _ = SideOf(this.docker.DescribeLayout(), id).Should().Be(side);
    }

    private static AnchorPosition SideOf(DockingLayout layout, string id)
        => layout.Edges.Single(edge => new DockingLayout([edge], []).GetOpenPanels().Contains(id, StringComparer.Ordinal)).Side;

    private Task ShowAsync(string id) => Preset.ShowAsync(this.docker, this.docker.CreateDockable<Dockable>(id));
}
