// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Tests.Mocks;
using Windows.Foundation;
using Windows.System;

namespace DroidNet.Docking.Tests;

#pragma warning disable CA2000 // Dispose objects before losing scope

/// <summary>Moving panels by choosing, with the keyboard as with the mouse.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory(nameof(DockingManeuver))]
public sealed class DockingManeuverTests : IDisposable
{
    private readonly TestWorkspace workspace = new();
    private readonly List<DockPanelViewModel> models = [];

    [TestCleanup]
    public void Dispose()
    {
        this.models.ForEach(model => model.IsActive = false);
        this.workspace.Dispose();
    }

    [TestMethod]
    [DataRow(VirtualKey.Right, "right")]
    [DataRow(VirtualKey.Down, "below")]
    [DataRow(VirtualKey.Left, "middle")]
    [DataRow(VirtualKey.Up, "middle")]
    public void ArrowKey_AimsAtTheNearestDockInThatDirection(VirtualKey key, string expected)
    {
        var middle = this.CreateModel("middle", new Rect(0, 0, 100, 100));
        _ = this.CreateModel("right", new Rect(106, 0, 100, 100));
        _ = this.CreateModel("far right", new Rect(212, 0, 100, 100));
        _ = this.CreateModel("below", new Rect(0, 106, 100, 100));
        StartMoving(middle);

        _ = middle.HandleManeuverKey(key).Should().BeTrue();

        _ = this.workspace.Docker.Maneuver!.Aimed.ActiveDockable!.Id.Should().Be(expected);
    }

    [TestMethod]
    [DataRow(VirtualKey.H, "Bottom:[A B]")]
    [DataRow(VirtualKey.L, "Bottom:[B A]")]
    [DataRow(VirtualKey.K, "Bottom:{A B}")]
    [DataRow(VirtualKey.J, "Bottom:{B A}")]
    [DataRow(VirtualKey.O, "Bottom:B|A")]
    public void ChoiceKey_OnAnotherDock_MovesToItsSide(VirtualKey key, string expected)
    {
        _ = this.workspace.Dock(new AnchorTop(), "A");
        _ = this.workspace.Dock(new AnchorBottom(), "B");
        var model = this.CreateModel(this.workspace["A"].Owner!, new Rect(0, 0, 100, 100));
        _ = this.CreateModel(this.workspace["B"].Owner!, new Rect(0, 106, 100, 100));
        StartMoving(model);

        _ = model.HandleManeuverKey(VirtualKey.Down);
        _ = model.HandleManeuverKey(key);

        _ = this.workspace.Describe().Should().Be(expected);
        _ = this.workspace.Docker.Maneuver.Should().BeNull();
    }

    [TestMethod]
    public void ChoiceKey_OnTheDockItself_MovesToTheEdge()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        StartMoving(model);

        _ = model.HandleManeuverKey(VirtualKey.H);

        _ = this.workspace.Describe().Should().Be("Bottom:A Left:B", "only the tab that shows is moved");
    }

    [TestMethod]
    public void TKey_TakesAllTabs()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        StartMoving(model);

        _ = model.HandleManeuverKey(VirtualKey.T);
        _ = model.IsMovingAll.Should().BeTrue();
        _ = model.HandleManeuverKey(VirtualKey.H);

        _ = this.workspace.Describe().Should().Be("Left:A|B");
    }

    [TestMethod]
    public void FKey_FloatsThePanel()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        StartMoving(model);

        _ = model.HandleManeuverKey(VirtualKey.F);

        _ = this.workspace.Describe().Should().Be("Bottom:A|(B)");
    }

    [TestMethod]
    public void FKey_InAHostThatMakesNoOthers_DoesNothing()
    {
        this.workspace.Host.CanCreateHost = false;
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        StartMoving(model);

        _ = model.HandleManeuverKey(VirtualKey.F);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
    }

    [TestMethod]
    public void Escape_EndsAndChangesNothing()
    {
        _ = this.workspace.Dock(new AnchorLeft(), "X");
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        var before = this.workspace.Docker.DescribeLayout();
        StartMoving(model);
        _ = model.HandleManeuverKey(VirtualKey.T);

        _ = model.HandleManeuverKey(VirtualKey.Escape);

        _ = this.workspace.Docker.Maneuver.Should().BeNull();
        _ = model.IsInDockingMode.Should().BeFalse();
        _ = this.workspace.Docker.DescribeLayout().Should().BeEquivalentTo(before);
    }

    [TestMethod]
    public void OnlyTheDockThatIsAimedAt_OffersItsSides()
    {
        var moved = this.CreateModel("moved", new Rect(0, 0, 100, 100));
        var first = this.CreateModel("first", new Rect(106, 0, 100, 100));
        var second = this.CreateModel("second", new Rect(212, 0, 100, 100));
        StartMoving(moved);

        first.Aim();
        second.Aim();

        _ = moved.OffersEdges.Should().BeTrue();
        _ = first.OffersSides.Should().BeFalse();
        _ = second.OffersSides.Should().BeTrue();
    }

    [TestMethod]
    public void Close_ClosesTheTabThatShows()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));

        model.CloseCommand.Execute(parameter: null);

        _ = this.workspace.Describe().Should().Be("Bottom:A|(B)");
    }

    [TestMethod]
    public async Task TabIsDropped_WhileADockIsMoved_EndsTheMove()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = this.workspace.Dock(new AnchorLeft(), "C");
        _ = await this.workspace.FloatAsync("C").ConfigureAwait(false);
        var floating = this.CreateModel(this.workspace["C"].Owner!, new Rect(0, 0, 100, 100));
        var model = this.CreateModel(this.workspace["A"].Owner!, new Rect(0, 106, 100, 100));
        StartMoving(model);
        _ = floating.CloseCommand.CanExecute(parameter: null).Should().BeFalse("nothing else is done while a dock is moved");

        var host = this.workspace.Docker.HostOf(this.workspace["C"].Owner!);
        _ = this.workspace.Docker.Attach(new DragEnd(this.workspace["B"], host, this.workspace["C"].Owner)).Should().BeTrue();

        _ = this.workspace.Docker.Maneuver.Should().BeNull();
        _ = floating.IsInDockingMode.Should().BeFalse();
        _ = floating.CloseCommand.CanExecute(parameter: null).Should().BeTrue();
    }

    [TestMethod]
    public void DockIsAway_WhenTheMoveEnds_IsNotInDockingModeAfterwards()
    {
        var moved = this.CreateModel("moved", new Rect(0, 0, 100, 100));
        var other = this.CreateModel("other", new Rect(106, 0, 100, 100));
        StartMoving(moved);

        other.IsActive = false;
        this.workspace.Docker.LeaveDockingMode();
        other.IsActive = true;

        _ = other.IsInDockingMode.Should().BeFalse();
    }

    [TestMethod]
    public void CloseAll_ClosesAllTabsAndKeepsTheirPlaces()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        this.workspace.Docker.Use(this.workspace["A"].Owner);

        model.CloseAllCommand.Execute(parameter: null);

        _ = this.workspace.Describe().Should().Be("Bottom:(A)|(B)");
        _ = this.workspace.Docker.DockInUse.Should().BeNull();
    }

    [TestMethod]
    public async Task CloseAll_OfAFloatingDock_ClosesItsHost()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        _ = await this.workspace.FloatAsync("A", "B").ConfigureAwait(false);
        var floating = this.workspace["A"].Owner!;
        var host = (TestDockingHost)this.workspace.Docker.HostOf(floating);
        var model = this.CreateModel(floating, new Rect(0, 0, 100, 100));

        model.CloseAllCommand.Execute(parameter: null);

        _ = this.workspace.Describe().Should().Be("Bottom:(A)|(B)|C");
        _ = host.IsClosed.Should().BeTrue();
    }

    [TestMethod]
    public void MoveAll_MovesEveryTab()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));

        model.ToggleMovingAllCommand.Execute(parameter: null);

        _ = model.MovesAll.Should().BeTrue("the box is checked, and can be cleared");
        _ = model.HandleManeuverKey(VirtualKey.H);
        _ = this.workspace.Describe().Should().Be("Left:A|B");
    }

    [TestMethod]
    public void MoveAll_WhileMoving_EndsTheMove()
    {
        var model = this.CreateModel(this.workspace.Dock(new AnchorBottom(), "A", "B"), new Rect(0, 0, 100, 100));
        StartMoving(model);

        model.ToggleMovingAllCommand.Execute(parameter: null);

        _ = this.workspace.Docker.Maneuver.Should().BeNull();
        _ = model.MovesAll.Should().BeFalse();
    }

    private static void StartMoving(DockPanelViewModel model) => model.ToggleDockingModeCommand.Execute(parameter: null);

    private DockPanelViewModel CreateModel(string id, Rect bounds)
        => this.CreateModel(this.workspace.Dock(new AnchorLeft(), id), bounds);

    // The view offers its dock as a target when the maneuver starts.
    private DockPanelViewModel CreateModel(IDock dock, Rect bounds)
    {
        var model = new DockPanelViewModel(dock) { IsActive = true };
        model.PropertyChanged += (_, args) =>
        {
            if (string.Equals(args.PropertyName, nameof(DockPanelViewModel.IsInDockingMode), StringComparison.Ordinal) && model.IsInDockingMode)
            {
                model.OfferTarget(() => bounds);
            }
        };
        this.models.Add(model);
        return model;
    }
}

#pragma warning restore CA2000 // Dispose objects before losing scope
