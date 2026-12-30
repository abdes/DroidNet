// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Documents;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.World;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Viewports.Unit.Tests;

/// <summary>
/// Viewport selection: how picks combine with the selection, which picked nodes a click, a
/// double-click or a marquee selects, and framing the selection.
/// </summary>
[TestClass]
[TestCategory("Viewport Selection")]
internal sealed class ViewportSelectionTests
{
    private static readonly RuntimeViewId ViewId = new(83);
    private static readonly NodeReference A = NodeReference.To(NodeId.New());
    private static readonly NodeReference B = NodeReference.To(NodeId.New());
    private static readonly NodeReference C = NodeReference.To(NodeId.New());

    // Car3, an instance root, and Door_FL, which its instance brought in below a nested instance.
    private static readonly NodeReference Car = NodeReference.To(NodeId.New());
    private static readonly NodeReference Door = new(Car.Node, NodePath.Of((NodeId[])[NodeId.New(), NodeId.New()]));
    private static readonly NodeReference Wheel = new(Car.Node, NodePath.Of((NodeId[])[NodeId.New()]));

    [TestMethod]
    public void Combine_Replace_ShouldSelectThePickedNodes()
        => _ = new ViewportSelection((NodeReference[])[B, C], ViewportSelectionMode.Replace).Combine((NodeReference[])[A]).Should().Equal(B, C);

    [TestMethod]
    public void Combine_ReplaceWithNothingPicked_ShouldClearTheSelection()
        => _ = new ViewportSelection([], ViewportSelectionMode.Replace).Combine((NodeReference[])[A, B]).Should().BeEmpty();

    [TestMethod]
    public void Combine_ReplaceWithNothingPickedAndNothingSelected_ShouldChangeNothing()
        => _ = new ViewportSelection([], ViewportSelectionMode.Replace).Combine([]).Should().BeNull();

    [TestMethod]
    public void Combine_AddOrToggleWithNothingPicked_ShouldChangeNothing()
    {
        _ = new ViewportSelection([], ViewportSelectionMode.Add).Combine((NodeReference[])[A]).Should().BeNull();
        _ = new ViewportSelection([], ViewportSelectionMode.Toggle).Combine((NodeReference[])[A]).Should().BeNull();
    }

    [TestMethod]
    public void Combine_Add_ShouldAppendThePickedNodesAndMakeTheLastActive()
        => _ = new ViewportSelection((NodeReference[])[A, C], ViewportSelectionMode.Add).Combine((NodeReference[])[A, B]).Should().Equal(B, A, C);

    [TestMethod]
    public void Combine_Toggle_ShouldRemoveSelectedNodesAndAddTheOthers()
        => _ = new ViewportSelection((NodeReference[])[A, C, C], ViewportSelectionMode.Toggle).Combine((NodeReference[])[A, B]).Should().Equal(B, C);

    [TestMethod]
    public async Task PickAsync_Click_ShouldSelectTheHitNearestThePointer()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(B, 0.5f), Hit(A, 2.0f), Hit(B, 3.0f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickAsync(new RuntimePickRect(10, 10, 7, 7), ViewportSelectionMode.Toggle, isMarquee: false).ConfigureAwait(false);

        _ = picked.Should().NotBeNull();
        _ = picked!.Nodes.Should().Equal(B);
        _ = picked.Mode.Should().Be(ViewportSelectionMode.Toggle);
    }

    [TestMethod]
    public async Task PickAsync_Marquee_ShouldSelectEveryHitWithTheNearestCentreActive()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(B, 0.5f), Hit(A, 2.0f), Hit(C, 3.0f), Hit(A, 4.0f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickAsync(new RuntimePickRect(0, 0, 100, 50), ViewportSelectionMode.Replace, isMarquee: true).ConfigureAwait(false);

        _ = picked!.Nodes.Should().Equal(A, C, B);
    }

    [TestMethod]
    public async Task PickAsync_ClickOnAnInstancedNode_ShouldSelectItsOutermostInstanceRoot()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(Door, 0.5f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickAsync(new RuntimePickRect(10, 10, 7, 7), ViewportSelectionMode.Replace, isMarquee: false).ConfigureAwait(false);

        _ = picked!.Nodes.Should().Equal((NodeReference[])[Car], "SI-13: a click on an instanced node selects its outermost instance root");
    }

    [TestMethod]
    public async Task PickAsync_ViewingPaneClickOnAnInstancedNode_ShouldSelectTheNodeItself()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(Door, 0.5f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        sut.Profile = ViewportProfile.Viewing;
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickAsync(new RuntimePickRect(10, 10, 7, 7), ViewportSelectionMode.Replace, isMarquee: false).ConfigureAwait(false);

        _ = picked!.Nodes.Should().Equal((NodeReference[])[Door], "model editor 5.2: a viewing pane looks at the model's own nodes");
    }

    [TestMethod]
    public async Task PickAsync_MarqueeOverAnInstance_ShouldSelectItsRootOnce()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(Door, 0.5f), Hit(A, 1.0f), Hit(Wheel, 2.0f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickAsync(new RuntimePickRect(0, 0, 100, 50), ViewportSelectionMode.Replace, isMarquee: true).ConfigureAwait(false);

        _ = picked!.Nodes.Should().Equal(A, Car);
    }

    [TestMethod]
    public async Task PickExactAsync_ShouldSelectOnlyTheNodeUnderTheDoubleClickHoweverDeep()
    {
        var engine = PickingEngine(new RuntimePickResult((RuntimePickHit[])[Hit(Door, 0.5f), Hit(A, 2.0f)], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickExactAsync(new RuntimePickRect(10, 10, 7, 7)).ConfigureAwait(false);

        _ = picked!.Nodes.Should().Equal((NodeReference[])[Door], "SI-13: a double-click selects the node that was double-clicked");
        _ = picked.Mode.Should().Be(ViewportSelectionMode.Replace, "a double-click replaces the selection whatever the modifiers");
        _ = picked.Combine((NodeReference[])[A, Car]).Should().Equal(Door);
    }

    [TestMethod]
    public async Task PickExactAsync_OnNothing_ShouldClearTheSelection()
    {
        var engine = PickingEngine(new RuntimePickResult([], WorldPosition: null));
        using var sut = CreateViewport(engine.Object);
        ViewportSelection? picked = null;
        sut.SelectionPicked = selection => picked = selection;

        await sut.PickExactAsync(new RuntimePickRect(10, 10, 7, 7)).ConfigureAwait(false);

        _ = picked!.Combine((NodeReference[])[Car]).Should().BeEmpty();
    }

    [TestMethod]
    public async Task PickAsync_WhenTheViewChangedMeanwhile_ShouldDropTheResult()
    {
        var pending = new TaskCompletionSource<RuntimePickResult?>();
        var engine = RunningEngine.CreateStrict();
        _ = engine.Setup(service => service.PickViewAsync(ViewId, It.IsAny<RuntimePickRect>())).Returns(pending.Task);
        using var sut = CreateViewport(engine.Object);
        var picks = 0;
        sut.SelectionPicked = _ => picks++;

        var pick = sut.PickAsync(new RuntimePickRect(0, 0, 7, 7), ViewportSelectionMode.Replace, isMarquee: false);
        sut.AssignedViewId = new RuntimeViewId(84);
        pending.SetResult(new RuntimePickResult((RuntimePickHit[])[Hit(A, 0.0f)], WorldPosition: null));
        await pick.ConfigureAwait(false);

        _ = picks.Should().Be(0);
    }

    [TestMethod]
    public async Task ClearSelection_ShouldClearAndDropAPickInFlight()
    {
        var pending = new TaskCompletionSource<RuntimePickResult?>();
        var engine = RunningEngine.CreateStrict();
        _ = engine.Setup(service => service.PickViewAsync(ViewId, It.IsAny<RuntimePickRect>())).Returns(pending.Task);
        using var sut = CreateViewport(engine.Object);
        var picks = new List<ViewportSelection>();
        sut.SelectionPicked = picks.Add;

        var pick = sut.PickAsync(new RuntimePickRect(0, 0, 7, 7), ViewportSelectionMode.Replace, isMarquee: false);
        sut.ClearSelection();
        pending.SetResult(new RuntimePickResult((RuntimePickHit[])[Hit(A, 0.0f)], WorldPosition: null));
        await pick.ConfigureAwait(false);

        _ = picks.Should().ContainSingle();
        _ = picks[0].Nodes.Should().BeEmpty();
        _ = picks[0].Mode.Should().Be(ViewportSelectionMode.Replace);
    }

    [TestMethod]
    public async Task FrameSelectionAsync_ShouldFrameTheSelectedNodesInstancedOnesIncluded()
    {
        var engine = RunningEngine.CreateStrict();
        _ = engine
            .Setup(service => service.FrameViewAsync(ViewId, It.Is<IReadOnlyList<NodeReference>>(nodes => nodes.SequenceEqual(new[] { A, Door }))))
            .ReturnsAsync(RuntimeFramingOutcome.Framed);
        using var sut = CreateViewport(engine.Object);
        sut.SelectedNodesProvider = () => (NodeReference[])[A, Door];

        await sut.FrameSelectionAsync().ConfigureAwait(false);

        engine.VerifyAll();
        _ = sut.IsNoticeVisible.Should().BeFalse();
    }

    [TestMethod]
    public async Task FrameSelectionAsync_WithNothingSelected_ShouldExplainInsteadOfMoving()
    {
        using var sut = CreateViewport(RunningEngine.CreateStrict().Object);
        sut.SelectedNodesProvider = () => [];

        await sut.FrameSelectionAsync().ConfigureAwait(false);

        _ = sut.Notice.Should().Be("Nothing selected to frame");
    }

    [TestMethod]
    public async Task FrameAllAsync_WhileLookingThroughASceneCamera_ShouldExplainTheRefusal()
    {
        var engine = RunningEngine.CreateStrict();
        _ = engine
            .Setup(service => service.FrameViewAsync(ViewId, It.Is<IReadOnlyList<NodeReference>>(nodes => nodes.Count == 0)))
            .ReturnsAsync(RuntimeFramingOutcome.ViewingSceneCamera);
        using var sut = CreateViewport(engine.Object);

        await sut.FrameAllAsync().ConfigureAwait(false);

        _ = sut.IsNoticeVisible.Should().BeTrue();
        _ = sut.Notice.Should().Contain("editor camera");
    }

    private static RuntimePickHit Hit(NodeReference node, float centerDistance) => new(node, Depth: 0.5f, GeometrySlot: 0, centerDistance);

    private static Mock<IEngineService> PickingEngine(RuntimePickResult result)
    {
        var engine = RunningEngine.CreateStrict();
        _ = engine.Setup(service => service.PickViewAsync(ViewId, It.IsAny<RuntimePickRect>())).ReturnsAsync(result);
        return engine;
    }

    private static ViewportViewModel CreateViewport(IEngineService engine)
        => new(
            DocumentId.New(),
            engine,
            Mock.Of<IOperationResultPublisher>(),
            new OperationStatusReducer(),
            NullLoggerFactory.Instance)
        {
            AssignedViewId = ViewId,
        };
}
