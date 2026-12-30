// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Numerics;
using AwesomeAssertions;
using DroidNet.Documents;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using Oxygen.Editor.LivePreview.Scenes;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Viewports.Unit.Tests;

/// <summary>
/// A pane keeps its camera state across view recreation (dock move, document switch, maximize)
/// and owns the camera preview inset composed over its view.
/// </summary>
[TestClass]
[TestCategory("Viewport Camera")]
internal sealed class ViewportViewLifetimeTests
{
    private static readonly SceneCameraChoice MainCamera = new(NodeId.FromValue(Guid.Parse("6c2e8b1f-3a4d-4f5e-9b6c-7d8e9f0a1b02")), "Main");
    private static readonly Guid Surface = Guid.Parse("0f1e2d3c-4b5a-4968-8776-655443322110");
    private static readonly RuntimeEditorCamera MovedCamera = new(
        new Vector3(4, -6, 9),
        Quaternion.CreateFromAxisAngle(Vector3.UnitZ, 0.7f),
        new Vector3(1, 2, 0),
        OrthographicSize: 7.5f);

    [TestMethod]
    public async Task RecreatedView_ShouldStartFromThePaneCameraState()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.OrthographicViews.Single(option => string.Equals(option.Label, "Top", StringComparison.Ordinal)).ChooseCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        await sut.ReleaseViewAsync().ConfigureAwait(false);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);

        _ = engine.Created.Should().HaveCount(2);
        _ = engine.Created[0].EditorCamera.Should().BeNull("a new pane frames the scene");
        var recreated = engine.Created[1];
        _ = recreated.CameraPreset.Should().Be(CameraViewPreset.Top);
        _ = recreated.EditorCamera.Should().Be(MovedCamera, "the pane read its editor camera before the view was released");
        _ = recreated.SceneCameraNodeId.Should().BeNull();
        _ = sut.AssignedViewId.Should().Be(engine.Ids[1]);
    }

    [TestMethod]
    public async Task RecreatedView_ShouldLookThroughAndResumePilotingItsCamera()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.PilotCameraAsync(MainCamera).ConfigureAwait(false);

        await sut.ReleaseViewAsync().ConfigureAwait(false);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);

        _ = engine.Created[1].SceneCameraNodeId.Should().Be(MainCamera.NodeId, "the viewed camera is part of the view's creation");
        engine.Service.Verify(service => service.SetViewScenePilotAsync(engine.Ids[1], pilot: true), Times.Once);
    }

    [TestMethod]
    public async Task EngineEnds_ForgetsTheViewsAndAsksTheDeadEngineNothing()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.SetInsetCameraAsync(MainCamera).ConfigureAwait(false);

        engine.ChangeState(EngineServiceState.Faulted);
        await sut.ReleaseViewAsync().ConfigureAwait(false);

        _ = sut.IsSceneShown.Should().BeFalse("the pane lets its surface go");
        _ = sut.AssignedViewId.IsValid.Should().BeFalse();
        _ = sut.AssignedInputTarget.Should().BeNull("input has nowhere to go");
        _ = engine.Destroyed.Should().BeEmpty("the views went with their engine");
    }

    [TestMethod]
    public async Task EngineRunsAgain_AsksForASurfaceOnceItsSceneIsShownAndKeepsItsCameras()
    {
        var engine = new FakeEngine();
        var preview = new Mock<IScenePreview>();
        using var sut = CreateViewport(engine.Service.Object, preview.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.RefreshEditorCameraAsync().ConfigureAwait(false);
        await sut.SetInsetCameraAsync(MainCamera).ConfigureAwait(false);
        var asked = new List<bool>();
        sut.PropertyChanged += (_, args) =>
        {
            if (string.Equals(args.PropertyName, nameof(ViewportViewModel.IsSceneShown), StringComparison.Ordinal))
            {
                asked.Add(sut.IsSceneShown);
            }
        };

        engine.ChangeState(EngineServiceState.Faulted);
        engine.ChangeState(EngineServiceState.Running);
        _ = asked.Should().Equal((bool[])[false], "an engine without the scene refuses a view");
        RaiseReady(preview, DocumentId.New());
        _ = asked.Should().Equal((bool[])[false], "that is the scene of another document");
        RaiseReady(preview, sut.DocumentId);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);

        _ = asked.Should().Equal(false, true);
        _ = engine.Created.Should().HaveCount(4, "the new engine gets the view and its inset again");
        _ = engine.Created[2].EditorCamera.Should().Be(MovedCamera);
        _ = engine.Created[3].SceneCameraNodeId.Should().Be(MainCamera.NodeId);
        _ = sut.AssignedViewId.Should().Be(engine.Ids[2]);
    }

    [TestMethod]
    public async Task InsetCamera_ShouldComposeAPreviewOverTheHostView()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);

        await sut.SetInsetCameraAsync(MainCamera).ConfigureAwait(false);

        var inset = engine.Created[1];
        _ = inset.InsetHost.Should().Be(engine.Ids[0]);
        _ = inset.CompositingTarget.Should().Be(Surface);
        _ = inset.SceneCameraNodeId.Should().Be(MainCamera.NodeId);
        _ = sut.InsetCamera.Should().Be(MainCamera);
    }

    [TestMethod]
    public async Task InsetCamera_ShouldHideWhileThePaneLooksThroughThatCamera()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.SetInsetCameraAsync(MainCamera).ConfigureAwait(false);

        await sut.LookThroughCameraAsync(MainCamera).ConfigureAwait(false);

        _ = engine.Destroyed.Should().Equal(engine.Ids[1]);
        _ = sut.InsetCamera.Should().BeNull();
    }

    [TestMethod]
    public async Task InsetCamera_ShouldWaitForTheHostViewAndFollowItsRecreation()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.SetInsetCameraAsync(MainCamera).ConfigureAwait(false);
        _ = engine.Created.Should().BeEmpty("an inset needs its host view");

        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        await sut.ReleaseViewAsync().ConfigureAwait(false);

        _ = engine.Created.Select(config => config.InsetHost).Should().Equal(null, engine.Ids[0]);
        _ = engine.Destroyed.Should().Equal((RuntimeViewId[])[engine.Ids[1], engine.Ids[0]], "the inset goes before its host");
    }

    [TestMethod]
    public async Task Pilot_ShouldLetOtherPanesStopPilotingFirst()
    {
        var engine = new FakeEngine();
        using var sut = CreateViewport(engine.Service.Object);
        await sut.CreateViewAsync(Surface, "Pane", 640, 480).ConfigureAwait(false);
        var piloting = new List<(ViewportViewModel Pane, NodeId Camera, bool PilotSent)>();
        sut.PilotStarting = (pane, camera) =>
        {
            piloting.Add((pane, camera, sut.IsPilotingSceneCamera));
            return Task.CompletedTask;
        };

        await sut.PilotCameraAsync(MainCamera).ConfigureAwait(false);

        _ = piloting.Should().Equal((sut, MainCamera.NodeId, false));
        _ = sut.IsPilotingSceneCamera.Should().BeTrue();
    }

    private static void RaiseReady(Mock<IScenePreview> preview, DocumentId document)
    {
        _ = preview.Setup(value => value.IsReady(document)).Returns(value: true);
        preview.Raise(value => value.ReadyChanged += null, preview.Object, new ScenePreviewEventArgs(document));
    }

    private static ViewportViewModel CreateViewport(IEngineService engine, IScenePreview? preview = null) =>
        new(
            DocumentId.New(),
            engine,
            Mock.Of<IOperationResultPublisher>(),
            new OperationStatusReducer(),
            NullLoggerFactory.Instance,
            preview)
        {
            SceneCamerasProvider = () => (SceneCameraChoice[])[MainCamera],
            PilotCommitDelay = TimeSpan.Zero,
        };

    /// <summary>An engine that records view creation and destruction and reports a moved editor camera.</summary>
    private sealed class FakeEngine
    {
        public FakeEngine()
        {
            _ = this.Service.SetupGet(service => service.InputCommands).Returns(Mock.Of<IRuntimeInputCommands>());
            _ = this.Service.Setup(service => service.CreateViewAsync(It.IsAny<RuntimeViewConfig>()))
                .ReturnsAsync((RuntimeViewConfig config) =>
                {
                    this.Created.Add(config);
                    var id = new RuntimeViewId((ulong)(100 + this.Ids.Count));
                    this.Ids.Add(id);
                    return id;
                });
            _ = this.Service.Setup(service => service.DestroyViewAsync(It.IsAny<RuntimeViewId>()))
                .ReturnsAsync((RuntimeViewId id) =>
                {
                    this.Destroyed.Add(id);
                    return true;
                });
            _ = this.Service.Setup(service => service.GetViewEditorCameraAsync(It.IsAny<RuntimeViewId>())).ReturnsAsync(MovedCamera);
            _ = this.Service.Setup(service => service.SetViewCameraPresetAsync(It.IsAny<RuntimeViewId>(), It.IsAny<CameraViewPreset>())).ReturnsAsync(value: true);
            _ = this.Service.Setup(service => service.SetViewCameraControlModeAsync(It.IsAny<RuntimeViewId>(), It.IsAny<CameraControlMode>())).ReturnsAsync(value: true);
            _ = this.Service.Setup(service => service.SetViewCameraMovementSpeedAsync(It.IsAny<RuntimeViewId>(), It.IsAny<float>())).ReturnsAsync(value: true);
            _ = this.Service.Setup(service => service.SetViewCameraSettingsAsync(It.IsAny<RuntimeViewId>(), It.IsAny<float>(), It.IsAny<float>(), It.IsAny<float>())).ReturnsAsync(value: true);
            _ = this.Service.Setup(service => service.SetViewSceneCameraAsync(It.IsAny<RuntimeViewId>(), It.IsAny<NodeId?>())).ReturnsAsync(value: true);
            _ = this.Service.Setup(service => service.SetViewScenePilotAsync(It.IsAny<RuntimeViewId>(), It.IsAny<bool>())).ReturnsAsync(value: true);
        }

        public Mock<IEngineService> Service { get; } = RunningEngine.CreateStrict();

        public List<RuntimeViewConfig> Created { get; } = [];

        public List<RuntimeViewId> Ids { get; } = [];

        public List<RuntimeViewId> Destroyed { get; } = [];

        public void ChangeState(EngineServiceState state)
        {
            var previous = this.Service.Object.State;
            _ = this.Service.SetupGet(service => service.State).Returns(state);
            this.Service.Raise(service => service.StateChanged += null, this.Service.Object, new EngineStateChangedEventArgs(Guid.NewGuid(), previous, state));
        }
    }
}
