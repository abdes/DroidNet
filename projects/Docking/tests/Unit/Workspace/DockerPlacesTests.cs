// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Tests.Mocks;
using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Tests.Workspace;

#pragma warning disable CA2000 // Dispose objects before losing scope

/// <summary>The places of panels: what changes them, and what does not.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory($"{nameof(Docker)}.Places")]
public sealed class DockerPlacesTests : IDisposable
{
    private readonly TestWorkspace workspace = new();

    private Docker Sut => this.workspace.Docker;

    [TestCleanup]
    public void Dispose() => this.workspace.Dispose();

    [TestMethod]
    [DataRow(AnchorPosition.Left, "A", "Bottom:[X A B C]")]
    [DataRow(AnchorPosition.Left, "B", "Bottom:[A X B C]")]
    [DataRow(AnchorPosition.Left, "C", "Bottom:[A B X C]")]
    [DataRow(AnchorPosition.Right, "A", "Bottom:[A X B C]")]
    [DataRow(AnchorPosition.Right, "B", "Bottom:[A B X C]")]
    [DataRow(AnchorPosition.Right, "C", "Bottom:[A B C X]")]
    [DataRow(AnchorPosition.Top, "B", "Bottom:[A {X B} C]")]
    [DataRow(AnchorPosition.Bottom, "B", "Bottom:[A {B X} C]")]
    public void Move_BesideADockOfARow_StandsOnThatSide(AnchorPosition side, string neighbor, string expected)
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A");
        _ = this.workspace.Dock(new AnchorRight(this.workspace["A"]), "B");
        _ = this.workspace.Dock(new AnchorRight(this.workspace["B"]), "C");
        _ = this.workspace.Dock(new AnchorTop(), "X");

        this.workspace.Move(new Anchor(side, this.workspace[neighbor]), "X");

        _ = this.workspace.Describe().Should().Be(expected);
    }

    [TestMethod]
    [DataRow(AnchorPosition.Top, "Left:{X A B}")]
    [DataRow(AnchorPosition.Bottom, "Left:{A X B}")]
    public void Move_BesideADockOfAColumn_StandsOnThatSide(AnchorPosition side, string expected)
    {
        _ = this.workspace.Dock(new AnchorLeft(), "A");
        _ = this.workspace.Dock(new AnchorBottom(this.workspace["A"]), "B");
        _ = this.workspace.Dock(new AnchorTop(), "X");

        this.workspace.Move(new Anchor(side, this.workspace["A"]), "X");

        _ = this.workspace.Describe().Should().Be(expected);
    }

    [TestMethod]
    public void Move_OneOfThreeTabs_LeavesTheOthersInOrder()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        this.workspace["B"].IsActive = true;

        this.workspace.Move(new AnchorLeft(), "B");

        _ = this.workspace.Describe().Should().Be("Bottom:A|C Left:B");
        _ = dock.ActiveDockable.Should().NotBeNull().And.NotBe(this.workspace["B"]);
        _ = this.workspace["B"].IsActive.Should().BeTrue();
    }

    [TestMethod]
    public void Move_AllTabs_KeepsTheDock()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B");

        this.Sut.Move(dock.Dockables.ToList(), new AnchorLeft());

        _ = this.workspace.Describe().Should().Be("Left:A|B");
        _ = this.workspace["A"].Owner.Should().BeSameAs(dock);
    }

    [TestMethod]
    public void Move_WithAnother_BecomesItsLastTab()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = this.workspace.Dock(new AnchorLeft(), "X");

        this.workspace.Move(new Anchor(AnchorPosition.With, this.workspace["A"]), "X");

        _ = this.workspace.Describe().Should().Be("Bottom:A|B|X");
        _ = this.workspace["X"].IsActive.Should().BeTrue();
    }

    [TestMethod]
    public void Move_RelativeToItself_ThrowsAndChangesNothing()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var before = this.workspace.Describe();
        using var anchor = new AnchorLeft(this.workspace["A"]);

        var act = () => this.workspace.Move(anchor, "A");

        _ = act.Should().Throw<ArgumentException>();
        _ = this.workspace.Describe().Should().Be(before);
    }

    [TestMethod]
    public void Move_TellsOneChange()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        var reasons = this.RecordChanges();

        this.workspace.Move(new AnchorLeft(), "B");

        _ = reasons.Should().Equal(LayoutChangeReason.Docking);
    }

    [TestMethod]
    public void Dock_ToAnEdgeWithRowsAndColumns_StandsNextToTheDocument()
    {
        // A and C above B, on the left.
        _ = this.workspace.Dock(new AnchorLeft(), "A");
        _ = this.workspace.Dock(new AnchorBottom(this.workspace["A"]), "B");
        _ = this.workspace.Dock(new AnchorRight(this.workspace["A"]), "C");

        _ = this.workspace.Dock(new AnchorLeft(), "X");

        _ = this.workspace.Describe().Should().Be("Left:[{[A C] B} X]");
    }

    [TestMethod]
    [DataRow(AnchorPosition.Left, "Left:[A B X]")]
    [DataRow(AnchorPosition.Right, "Right:[X B A]")]
    [DataRow(AnchorPosition.Top, "Top:{A B X}")]
    [DataRow(AnchorPosition.Bottom, "Bottom:{X B A}")]
    public void Dock_ThirdToAnEdge_StandsNextToTheDocument(AnchorPosition edge, string expected)
    {
        _ = this.workspace.Dock(new Anchor(edge), "A");
        _ = this.workspace.Dock(new Anchor(edge), "B");

        _ = this.workspace.Dock(new Anchor(edge), "X");

        _ = this.workspace.Describe().Should().Be(expected);
    }

    [TestMethod]
    public async Task Float_OneOfThree_KeepsItsPlaceAsync()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");

        var floats = await this.workspace.FloatAsync("B").ConfigureAwait(true);

        _ = floats.Should().BeTrue();
        _ = this.workspace.Describe().Should().Be("Bottom:A|(B)|C");
        _ = dock.Dockables.Should().Equal(this.workspace["A"], this.workspace["C"]);
        _ = this.workspace["B"].Owner!.State.Should().Be(DockingState.Floating);
        _ = this.Sut.HostOf(this.workspace["B"].Owner!).Should().BeSameAs(this.workspace.Host.Created.Single());
    }

    [TestMethod]
    public async Task PinDock_OfAFloatingDock_PutsThePanelBackBetweenTheOthersAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        _ = await this.workspace.FloatAsync("B").ConfigureAwait(true);

        this.Sut.PinDock(this.workspace["B"].Owner!);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B|C");
        _ = this.workspace["B"].IsActive.Should().BeTrue();
        _ = this.workspace.Host.Created.Single().IsClosed.Should().BeTrue();
    }

    [TestMethod]
    public async Task PinDock_WhenTheNeighborsMoved_GoesToItsOwnEdgeAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        this.workspace.Move(new AnchorRight(), "B", "C");

        this.Sut.PinDock(this.workspace["A"].Owner!);

        _ = this.workspace.Describe().Should().Be("Bottom:A Right:B|C");
    }

    [TestMethod]
    public async Task PinDock_SeveralPanels_EachGoesToItsOwnPlaceAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = this.workspace.Dock(new AnchorLeft(), "X");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        var floating = this.workspace["A"].Owner!;
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["X"], this.Sut.HostOf(floating), floating)).Should().BeTrue();

        this.Sut.PinDock(floating);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B Left:X");
    }

    [TestMethod]
    public async Task Float_Again_GoesWhereItWasAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        this.workspace.Host.Created[0].Placement = "over there";
        this.Sut.PinDock(this.workspace["A"].Owner!);

        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);

        _ = this.workspace.Host.Created[1].Placement.Should().Be("over there");
    }

    [TestMethod]
    [DataRow(false, false)]
    [DataRow(true, true)]
    public async Task Float_WithoutAnotherHost_ChangesNothingAsync(bool canCreate, bool fails)
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        this.workspace.Host.CanCreateHost = canCreate;
        this.workspace.Host.FailsToCreate = fails;
        var before = this.Sut.DescribeLayout();

        var floats = await this.workspace.FloatAsync("A").ConfigureAwait(true);

        _ = floats.Should().BeFalse();
        _ = this.workspace["A"].Owner!.State.Should().Be(DockingState.Pinned);
        _ = this.Sut.DescribeLayout().Should().BeEquivalentTo(before);
    }

    [TestMethod]
    public void MinimizedDock_ShowsTheTabThatIsAskedFor()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        this.workspace["A"].IsActive = true;
        this.Sut.MinimizeDock(dock);

        _ = this.Sut.ShowAsync(this.workspace["C"]);

        _ = dock.State.Should().Be(DockingState.Pinned);
        _ = dock.ActiveDockable.Should().Be(this.workspace["C"]);
    }

    [TestMethod]
    public void Show_APanelThatWasClosed_ComesBackToItsPlace()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        this.Sut.Close(this.workspace["B"]);
        _ = this.workspace.Describe().Should().Be("Bottom:A|(B)|C");

        _ = this.Sut.ShowAsync(this.workspace.Create("B"));

        _ = this.workspace.Describe().Should().Be("Bottom:A|B|C");
    }

    [TestMethod]
    public void Show_WhenTheWholeDockWasClosed_ComesBackToItsEdge()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A");
        _ = this.workspace.Dock(new AnchorLeft(), "X");
        this.Sut.CloseDock(dock);
        _ = this.workspace.Describe().Should().Be("Bottom:(A) Left:X");

        _ = this.Sut.ShowAsync(this.workspace.Create("A"), new AnchorRight());

        _ = this.workspace.Describe().Should().Be("Bottom:A Left:X");
    }

    [TestMethod]
    public void Show_APanelWithoutAPlace_GoesToTheAnchor()
    {
        _ = this.Sut.ShowAsync(this.workspace.Create("A"), new AnchorRight());
        _ = this.Sut.ShowAsync(this.workspace.Create("B"));

        _ = this.workspace.Describe().Should().Be("Right:A Left:B");
    }

    [TestMethod]
    [DataRow(0, "Bottom:C|A|B")]
    [DataRow(1, "Bottom:A|C|B")]
    [DataRow(2, "Bottom:A|B|C")]
    public void Drop_AmongItsOwnTabs_ChangesTheOrder(int position, string expected)
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");

        var accepted = this.workspace.Host.Drop(new DragEnd(this.workspace["C"], this.workspace.Host, dock, position));

        _ = accepted.Should().BeTrue();
        _ = this.workspace.Describe().Should().Be(expected);
    }

    [TestMethod]
    public void Drop_BeforeATab_GetsThePlaceDirectlyBeforeIt()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        _ = this.workspace.Dock(new AnchorLeft(), "X");
        this.Sut.Close(this.workspace["B"]);

        // A and C show, so C is the second.
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["X"], this.workspace.Host, dock, 1));

        _ = this.workspace.Describe().Should().Be("Bottom:A|(B)|X|C");
    }

    [TestMethod]
    public void Drop_InAnotherHost_FloatsAndKeepsThePlace()
    {
        var dock = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var made = new TestDockingHost(this.workspace.Host);

        var accepted = this.workspace.Host.Drop(new DragEnd(this.workspace["A"], made));

        _ = accepted.Should().BeTrue();
        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B");
        _ = this.Sut.HostOf(this.workspace["A"].Owner!).Should().BeSameAs(made);
        _ = dock.Dockables.Should().Equal(this.workspace["B"]);
    }

    [TestMethod]
    public void Drop_FromAFloatingHostToTheMainOne_HasItsPlaceThere()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var left = this.workspace.Dock(new AnchorLeft(), "X");
        var made = new TestDockingHost(this.workspace.Host);
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["A"], made));

        _ = made.Drop(new DragEnd(this.workspace["A"], this.workspace.Host, left, 0));

        _ = this.workspace.Describe().Should().Be("Bottom:B Left:A|X");
        _ = made.IsClosed.Should().BeTrue("its last panel left");
    }

    [TestMethod]
    public void Drop_FromOneFloatingHostToAnother_LeavesThePlaces()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var first = new TestDockingHost(this.workspace.Host);
        var second = new TestDockingHost(this.workspace.Host);
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["A"], first));
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["B"], second));

        _ = first.Drop(new DragEnd(this.workspace["A"], second, this.workspace["B"].Owner, 0));

        _ = this.workspace.Describe().Should().Be("Bottom:(A)|(B)");
        _ = this.workspace["B"].Owner!.Dockables.Should().Equal(this.workspace["A"], this.workspace["B"]);
        _ = first.IsClosed.Should().BeTrue();
    }

    [TestMethod]
    public void Drop_InTheHostOfAnotherDocker_IsRefused()
    {
        using var other = new TestWorkspace();
        var otherDock = other.Dock(new AnchorLeft(), "X");
        _ = this.workspace.Dock(new AnchorBottom(), "A");

        var accepted = this.workspace.Host.Drop(new DragEnd(this.workspace["A"], other.Host, otherDock));

        _ = accepted.Should().BeFalse();
        _ = this.workspace.Describe().Should().Be("Bottom:A");
        _ = other.Describe().Should().Be("Left:X");
    }

    [TestMethod]
    public void Drop_ThatIsRefused_ClosesTheHostThatWasMadeForIt()
    {
        var made = new TestDockingHost(this.workspace.Host);
        var center = this.Sut.CreateDockable<Dockable>("document");

        var accepted = this.workspace.Host.Drop(new DragEnd(center, made));

        _ = accepted.Should().BeFalse("the panel is in no dock");
        _ = made.IsClosed.Should().BeTrue();
    }

    [TestMethod]
    public void HostClosedByAPerson_ClosesItsPanelsAndKeepsTheirPlaces()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var made = new TestDockingHost(this.workspace.Host);
        _ = this.workspace.Host.Drop(new DragEnd(this.workspace["A"], made));

        made.CloseByPerson();

        _ = this.Sut.FindDockable("A").Should().BeNull();
        _ = this.Sut.DescribeLayout().Floating.Should().ContainSingle().Which.Panels.Should().Equal(new PanelPlace("A", PanelAbsence.Closed));
        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B");
    }

    [TestMethod]
    [DataRow(false)]
    [DataRow(true)]
    public async Task Show_APanelThatWasClosedWhileItFloated_FloatsWhereItWasAsync(bool closesHost)
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A").ConfigureAwait(true);
        if (closesHost)
        {
            this.workspace.Host.Created[0].CloseByPerson();
        }
        else
        {
            this.Sut.Close(this.workspace["A"]);
        }

        await this.Sut.ShowAsync(this.workspace.Create("A"), new AnchorRight()).ConfigureAwait(true);

        _ = this.workspace["A"].Owner!.State.Should().Be(DockingState.Floating);
        _ = this.workspace.Host.Created[1].Placement.Should().Be("over there");
        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B");
        _ = this.Sut.DockInUse.Should().Be(this.workspace["A"].Owner);
    }

    [TestMethod]
    public async Task Show_PanelsOfOneClosedHost_FloatTogetherAgainAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        await this.FloatTogetherAsync("over there", "A", "B").ConfigureAwait(true);
        this.workspace.Host.Created[0].CloseByPerson();

        await this.Sut.ShowAsync(this.workspace.Create("B")).ConfigureAwait(true);
        await this.Sut.ShowAsync(this.workspace.Create("A")).ConfigureAwait(true);

        _ = this.workspace["B"].Owner!.Dockables.Should().Equal(this.workspace["A"], this.workspace["B"]);
        _ = this.workspace.Host.Created.Should().HaveCount(2);
    }

    [TestMethod]
    public async Task Show_AClosedPanelOfAHostThatIsOpen_ComesBackToItsTabAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A", "B").ConfigureAwait(true);
        this.Sut.Close(this.workspace["A"]);

        await this.Sut.ShowAsync(this.workspace.Create("A")).ConfigureAwait(true);

        _ = this.workspace["B"].Owner!.Dockables.Should().Equal(this.workspace["A"], this.workspace["B"]);
        _ = this.workspace.Host.Created.Should().ContainSingle();
    }

    [TestMethod]
    [DataRow(false, false)]
    [DataRow(true, true)]
    public async Task Show_WhenNoHostCanBeMade_IsDockedInItsPlaceAsync(bool canCreate, bool fails)
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A").ConfigureAwait(true);
        this.Sut.Close(this.workspace["A"]);
        this.workspace.Host.CanCreateHost = canCreate;
        this.workspace.Host.FailsToCreate = fails;

        await this.Sut.ShowAsync(this.workspace.Create("A")).ConfigureAwait(true);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
        _ = this.Sut.DescribeLayout().Floating.Should().BeEmpty();
    }

    [TestMethod]
    public async Task Show_APanelThatWasPutBackAndThenClosed_IsDockedAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A").ConfigureAwait(true);
        this.Sut.PinDock(this.workspace["A"].Owner!);
        this.Sut.Close(this.workspace["A"]);

        await this.Sut.ShowAsync(this.workspace.Create("A")).ConfigureAwait(true);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
    }

    [TestMethod]
    public async Task Show_TwiceWhileTheHostIsMade_MakesOneAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A").ConfigureAwait(true);
        this.Sut.Close(this.workspace["A"]);
        var ready = new TaskCompletionSource();
        this.workspace.Host.Ready = ready.Task;
        var panel = this.workspace.Create("A");

        var first = this.Sut.ShowAsync(panel);
        var second = this.Sut.ShowAsync(panel);
        ready.SetResult();
        await Task.WhenAll(first, second).ConfigureAwait(true);

        _ = panel.Owner!.State.Should().Be(DockingState.Floating);
        _ = this.workspace.Host.Created.Should().HaveCount(2);
    }

    [TestMethod]
    public async Task Show_APanelThatIsClosedWhileItsHostIsMade_LeavesNoHostAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        await this.FloatTogetherAsync("over there", "A").ConfigureAwait(true);
        this.Sut.Close(this.workspace["A"]);
        var before = this.Sut.DescribeLayout();
        var ready = new TaskCompletionSource();
        this.workspace.Host.Ready = ready.Task;

        var shown = this.Sut.ShowAsync(this.workspace.Create("A"));
        this.Sut.Close(this.workspace["A"]);
        ready.SetResult();
        await shown.ConfigureAwait(true);

        _ = this.workspace.Host.Created[1].IsClosed.Should().BeTrue();
        _ = this.Sut.DescribeLayout().Should().BeEquivalentTo(before);
    }

    [TestMethod]
    public void Move_ToAnEdge_TakesNoSizeThatWasOnlyLeftOver()
    {
        // At the bottom a dock is as wide as the window, whoever measures it.
        var dock = this.workspace.Dock(new AnchorBottom(), "A");
        this.Sut.ResizeDock(dock, new Width(1600), new Height(170));

        this.workspace.Move(new AnchorLeft(), "A");

        _ = dock.Width.Should().NotBe(new Width(1600));
        _ = dock.Width.IsNullOrEmpty.Should().BeFalse();
    }

    private async Task FloatTogetherAsync(string placement, params string[] ids)
    {
        _ = await this.workspace.FloatAsync(ids).ConfigureAwait(true);
        this.workspace.Host.Created[^1].Placement = placement;
    }

    private List<LayoutChangeReason> RecordChanges()
    {
        List<LayoutChangeReason> reasons = [];
        this.Sut.LayoutChanged += (_, args) => reasons.Add(args.Reason);
        return reasons;
    }
}

#pragma warning restore CA2000 // Dispose objects before losing scope
