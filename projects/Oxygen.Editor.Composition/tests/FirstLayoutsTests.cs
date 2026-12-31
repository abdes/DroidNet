// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Docking;
using Oxygen.Editor.Workspace;

namespace Oxygen.Editor.Composition.UI.Tests;

/// <summary>The first layout that each kind of document has.</summary>
[TestClass]
[TestCategory("Workspace layouts")]
public sealed class FirstLayoutsTests
{
    [TestMethod]
    public void Scene_HasTheExplorerOverThePropertiesAtTheRightAndTheOthersBelow()
    {
        var layout = FirstLayouts.Scene.CreateLayout();

        _ = layout.Floating.Should().BeEmpty();
        _ = layout.Edges.Select(static edge => edge.Side).Should().Equal(AnchorPosition.Right, AnchorPosition.Bottom);
        var right = layout.Edges[0].Content.Column!;
        _ = right.Select(static dock => dock.Panels!.Single().Id).Should().Equal("se", "props");
        _ = right[0].Width.Should().Be("350");
        var bottom = layout.Edges[1].Content;
        _ = bottom.Panels!.Select(static panel => panel.Id).Should().Equal("content", "log", "cook", "problems", "inspect");
        _ = bottom.Height.Should().Be("340");
    }

    [TestMethod]
    public void Material_LeavesOutThePanelsOfAScene()
    {
        var layout = FirstLayouts.Material.CreateLayout();

        _ = layout.GetOpenPanels().Should().Equal("content", "log", "cook", "problems", "inspect");
        _ = layout.Edges.Should().ContainSingle().Which.Side.Should().Be(AnchorPosition.Bottom);
    }

    [TestMethod]
    public void Model_IsLikeASceneAndHasALayoutOfItsOwn()
    {
        _ = FirstLayouts.Model.CreateLayout().Should().BeEquivalentTo(FirstLayouts.Scene.CreateLayout());
        _ = FirstLayouts.Model.Name.Should().NotBe(FirstLayouts.Scene.Name);
    }
}
