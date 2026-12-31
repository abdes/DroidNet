// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Tests.Mocks;

namespace DroidNet.Docking.Tests.Workspace;

#pragma warning disable CA2000 // Dispose objects before losing scope

/// <summary>Describing an arrangement, and coming back to it.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory(nameof(DockingLayout))]
public sealed class DockingLayoutTests : IDisposable
{
    private static readonly PanelPlace[] OnlyA = [new("A")];
    private static readonly PanelPlace[] OnlyClosedA = [new("A", PanelAbsence.Closed)];

    private readonly TestWorkspace workspace = new();

    [TestCleanup]
    public void Dispose() => this.workspace.Dispose();

    [TestMethod]
    [DataRow(1)]
    [DataRow(2)]
    [DataRow(3)]
    [DataRow(4)]
    [DataRow(5)]
    public async Task Restore_WhatWasDescribed_IsTheSameArrangementAsync(int seed)
    {
        await this.ChangeAtRandomAsync(new Dice((uint)seed), 300).ConfigureAwait(true);
        var layout = this.workspace.Docker.DescribeLayout();
        using var other = new TestWorkspace();

        await other.Docker.RestoreLayoutAsync(layout, other.Create).ConfigureAwait(true);

        _ = other.Docker.DescribeLayout().Should().BeEquivalentTo(layout, options => options.WithStrictOrdering());
    }

    [TestMethod]
    [DataRow(1)]
    [DataRow(2)]
    [DataRow(3)]
    [DataRow(4)]
    [DataRow(5)]
    public async Task Restore_InADockerThatHasAnotherArrangement_IsTheSameArrangementAsync(int seed)
    {
        await this.ChangeAtRandomAsync(new Dice((uint)seed), 200).ConfigureAwait(true);
        var layout = this.workspace.Docker.DescribeLayout();
        await this.ChangeAtRandomAsync(new Dice((uint)seed + 100), 200).ConfigureAwait(true);

        await this.workspace.Docker.RestoreLayoutAsync(layout, this.workspace.Create).ConfigureAwait(true);

        _ = this.workspace.Docker.DescribeLayout().Should().BeEquivalentTo(layout, options => options.WithStrictOrdering());
    }

    [TestMethod]
    public async Task Restore_APanelThatFloatsAlready_KeepsItsHostAndMovesItAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B", "C");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        var host = this.workspace.Host.Created.Single();
        host.Placement = "over there";
        var layout = this.workspace.Docker.DescribeLayout();
        host.Placement = "elsewhere";
        this.workspace.Docker.Close(this.workspace["B"]);

        await this.workspace.Docker.RestoreLayoutAsync(layout, this.workspace.Create).ConfigureAwait(true);

        _ = this.workspace.Host.Created.Should().ContainSingle("no other host was made");
        _ = host.IsClosed.Should().BeFalse();
        _ = host.Placement.Should().Be("over there");
        _ = this.workspace.Docker.HostOf(this.workspace["A"].Owner!).Should().BeSameAs(host);
        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B|C");
    }

    [TestMethod]
    public async Task Restore_WithoutThePanelThatFloats_ClosesItsHostAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var layout = this.workspace.Docker.DescribeLayout();
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);

        await this.workspace.Docker.RestoreLayoutAsync(layout, this.workspace.Create).ConfigureAwait(true);

        _ = this.workspace.Host.Created.Should().ContainSingle().Which.IsClosed.Should().BeTrue();
        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
    }

    [TestMethod]
    public async Task Restore_AFloatingPanel_LeavesPeopleWhereTheyWorkAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        using var other = new TestWorkspace();

        await other.Docker.RestoreLayoutAsync(this.workspace.Docker.DescribeLayout(), other.Create).ConfigureAwait(true);

        _ = this.workspace.Host.Created.Single().IsActivated.Should().BeTrue("somebody floated the panel");
        _ = other.Host.Created.Single().IsActivated.Should().BeFalse("nobody touched it");
    }

    [TestMethod]
    public async Task Restore_InTheSameDocker_KeepsThePanelsAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var layout = this.workspace.Docker.DescribeLayout();
        var panel = this.workspace["A"];
        this.workspace.Move(new AnchorLeft(), "A");
        _ = this.workspace.Dock(new AnchorRight(), "new");

        await this.workspace.Docker.RestoreLayoutAsync(layout, _ => null).ConfigureAwait(true);

        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
        _ = this.workspace["A"].Should().BeSameAs(panel);
        _ = this.workspace.Docker.FindDockable("new").Should().BeNull("the layout does not name it");
    }

    [TestMethod]
    public async Task Restore_WithAPanelThatCannotBeMade_LeavesTheOthersAsync()
    {
        _ = this.workspace.Dock(new AnchorLeft(), "A");
        _ = this.workspace.Dock(new AnchorRight(this.workspace["A"]), "gone");
        _ = this.workspace.Dock(new AnchorBottom(), "B", "gone too");
        var layout = this.workspace.Docker.DescribeLayout();
        using var other = new TestWorkspace();

        await other.Docker.RestoreLayoutAsync(
            layout,
            id => id.StartsWith("gone", StringComparison.Ordinal) ? null : other.Create(id)).ConfigureAwait(true);

        _ = other.Describe().Should().Be("Left:A Bottom:B");
        _ = other["A"].Owner!.Width.Should().Be(this.workspace["A"].Owner!.Width);
    }

    [TestMethod]
    public async Task Restore_InAHostThatMakesNoOthers_DocksWhatFloatedAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        var layout = this.workspace.Docker.DescribeLayout();
        using var other = new TestWorkspace();
        other.Host.CanCreateHost = false;

        await other.Docker.RestoreLayoutAsync(layout, other.Create).ConfigureAwait(true);

        _ = other.Describe().Should().Be("Bottom:A|B");
    }

    [TestMethod]
    public async Task Restore_FloatingPanels_GivesTheirHostItsOwnWordsAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        this.workspace.Host.Created.Single().Placement = "over there";
        var layout = this.workspace.Docker.DescribeLayout();
        using var other = new TestWorkspace();

        await other.Docker.RestoreLayoutAsync(layout, other.Create).ConfigureAwait(true);

        _ = other.Host.Created.Should().ContainSingle().Which.Placement.Should().Be("over there");
        _ = other.Describe().Should().Be("Bottom:(A)|B");
    }

    [TestMethod]
    public async Task Restore_APanelThatWasClosedWhileItFloated_FloatsWhenItIsShownAsync()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(true);
        this.workspace.Host.Created.Single().Placement = "over there";
        this.workspace.Docker.Close(this.workspace["A"]);
        var layout = this.workspace.Docker.DescribeLayout();
        using var other = new TestWorkspace();

        await other.Docker.RestoreLayoutAsync(layout, other.Create).ConfigureAwait(true);
        _ = other.Host.Created.Should().BeEmpty("nothing floats yet");
        await other.Docker.ShowAsync(other.Create("A")).ConfigureAwait(true);

        _ = other["A"].Owner!.State.Should().Be(DockingState.Floating);
        _ = other.Host.Created.Should().ContainSingle().Which.Placement.Should().Be("over there");
    }

    [TestMethod]
    public void Dispose_TellsOfNoOtherArrangement()
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var changes = 0;
        this.workspace.Docker.LayoutChanged += (_, _) => changes++;

        this.workspace.Docker.Dispose();

        _ = changes.Should().Be(0);
    }

    [TestMethod]
    [DynamicData(nameof(Contradictions))]
    public async Task Restore_AContradiction_IsRefusedAsAWholeAsync(DockingLayout layout)
    {
        _ = this.workspace.Dock(new AnchorBottom(), "A", "B");
        var before = this.workspace.Docker.DescribeLayout();

        var act = () => this.workspace.Docker.RestoreLayoutAsync(layout, this.workspace.Create);

        _ = layout.CanBeRestored().Should().BeFalse();
        _ = await act.Should().ThrowAsync<ArgumentException>().ConfigureAwait(true);
        _ = this.workspace.Docker.DescribeLayout().Should().BeEquivalentTo(before);
    }

    private static IEnumerable<object[]> Contradictions()
    {
        var dock = DockOf(new PanelPlace("A"));
        var left = new DockingEdge(AnchorPosition.Left, dock);

        // One panel in two places, one edge twice, a row that is a dock, a panel that floats nowhere, one that floats and is in its
        // place, and one that is closed in a host and is in its place.
        yield return [Docked(left, new(AnchorPosition.Right, dock))];
        yield return [Docked(left, new(AnchorPosition.Left, DockOf(new PanelPlace("B"))))];
        yield return [Docked(new DockingEdge(AnchorPosition.Left, dock with { Row = [] }))];
        yield return [Docked(new DockingEdge(AnchorPosition.Left, DockOf(new PanelPlace("A", PanelAbsence.Floating))))];
        yield return [Docked(left) with { Floating = new[] { new FloatingPanels(OnlyA, Shown: null, Host: null) } }];
        yield return [Docked(left) with { Floating = new[] { new FloatingPanels(OnlyClosedA, Shown: null, Host: null) } }];

        static DockingPart DockOf(params PanelPlace[] panels) => new() { Panels = panels };

        static DockingLayout Docked(params DockingEdge[] edges) => new(edges, []);
    }

    // Does what people do, in any order.
    private async Task ChangeAtRandomAsync(Dice dice, int steps)
    {
        var docker = this.workspace.Docker;
        AnchorPosition[] sides = [AnchorPosition.Left, AnchorPosition.Right, AnchorPosition.Top, AnchorPosition.Bottom];
        AnchorPosition[] places = [.. sides, AnchorPosition.With];
        for (var id = 0; id < 8; id++)
        {
            if (docker.FindDockable($"P{id}") is null)
            {
                await docker.ShowAsync(this.workspace.Create($"P{id}"), new Anchor(Pick(sides))).ConfigureAwait(true);
            }
        }

        for (var step = 0; step < steps; step++)
        {
            var panel = docker.FindDockable($"P{dice.Roll(8)}");
            if (panel is null)
            {
                await docker.ShowAsync(this.workspace.Create(Enumerable.Range(0, 8).Select(id => $"P{id}").First(id => docker.FindDockable(id) is null))).ConfigureAwait(true);
                continue;
            }

            var owner = panel.Owner!;
            var others = docker.Dockables.Where(other => other.Owner != owner && other.Owner!.State == DockingState.Pinned).ToList();
            switch (dice.Roll(8))
            {
                case 0:
                    this.workspace.Move(new Anchor(Pick(sides)), panel.Id);
                    break;
                case 1 or 2 when others.Count != 0:
                    this.workspace.Move(new Anchor(Pick(places), Pick(others)), panel.Id);
                    break;
                case 3:
                    _ = await this.workspace.FloatAsync(panel.Id).ConfigureAwait(true);
                    break;
                case 4 when others.Count != 0:
                    _ = docker.Attach(new DragEnd(panel, docker.Host, Pick(others).Owner, dice.Roll(3)));
                    break;
                case 5:
                    docker.Close(panel);
                    break;
                case 6 when owner.State == DockingState.Pinned:
                    docker.MinimizeDock(owner);
                    break;
                case 7:
                    docker.PinDock(owner);
                    break;
                default:
                    panel.IsActive = true;
                    break;
            }
        }

        T Pick<T>(IReadOnlyList<T> from) => from[dice.Roll(from.Count)];
    }

    // The same seed gives the same numbers, on every machine.
    private sealed class Dice(uint seed)
    {
        private uint state = seed;

        public int Roll(int sides)
        {
            this.state = unchecked((this.state * 1664525) + 1013904223);
            return (int)((this.state >> 16) % (uint)sides);
        }
    }
}

#pragma warning restore CA2000 // Dispose objects before losing scope
