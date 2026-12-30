// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Tests.Mocks;
using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Tests.Workspace;

/// <summary>Which dock people work in, through everything that can happen to it.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory(nameof(Docker))]
public sealed class DockerUseTests : IDisposable
{
    private readonly TestWorkspace workspace = new();

    public DockerUseTests()
    {
        _ = this.workspace.Dock(AnchorPosition.Bottom, "A", "B");
        _ = this.workspace.Dock(AnchorPosition.Left, "C");
    }

    private Docker Docker => this.workspace.Docker;

    [TestCleanup]
    public void Dispose() => this.workspace.Dispose();

    [TestMethod]
    public void Use_AnotherDock_TellsOnce()
    {
        var told = 0;
        this.Docker.DockInUseChanged += (_, _) => told++;

        this.Docker.Use(this.DockOf("A"));
        this.Docker.Use(this.DockOf("A"));

        _ = this.Docker.DockInUse.Should().Be(this.DockOf("A"));
        _ = told.Should().Be(1);
    }

    [TestMethod]
    public void Use_DockThatHasLeft_IsIgnored()
    {
        var left = this.DockOf("C");
        this.Docker.Close(this.workspace["C"]);
        this.Docker.Use(this.DockOf("A"));
        this.Docker.ForgetPlace("C");

        this.Docker.Use(left);

        _ = this.Docker.DockInUse.Should().Be(this.DockOf("A"));
    }

    [TestMethod]
    public async Task Float_TheFloatingDockIsInUse()
    {
        this.Docker.Use(this.DockOf("C"));

        _ = await this.workspace.FloatAsync("A").ConfigureAwait(false);

        this.ShouldBeInUse("A");
        _ = this.DockOf("A").State.Should().Be(DockingState.Floating);
    }

    [TestMethod]
    public async Task Drop_IntoAFloatingDock_ItIsInUse()
    {
        _ = await this.workspace.FloatAsync("C").ConfigureAwait(false);
        this.Docker.Use(this.DockOf("A"));

        this.Drop("B", onto: "C");

        this.ShouldBeInUse("B");
        _ = this.DockOf("B").Should().Be(this.DockOf("C"));
        _ = this.DockOf("B").ActiveDockable.Should().Be(this.workspace["B"]);
    }

    [TestMethod]
    public async Task Drop_OfTheLastTabOfAWindow_ItsNewDockIsInUse()
    {
        _ = await this.workspace.FloatAsync("C").ConfigureAwait(false);
        this.Docker.Use(this.DockOf("C"));

        this.Drop("C", onto: "A");

        this.ShouldBeInUse("C");
        _ = this.DockOf("C").Should().Be(this.DockOf("A"));
        _ = this.DockOf("C").ActiveDockable.Should().Be(this.workspace["C"]);
    }

    [TestMethod]
    public async Task PutBack_ThePlaceOfThePanelThatShowsIsInUse()
    {
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(false);
        this.Drop("C", onto: "A");
        _ = this.Docker.ShowAsync(this.workspace["A"]);

        this.Docker.PinDock(this.DockOf("A"));

        this.ShouldBeInUse("A");
        _ = this.DockOf("A").Should().Be(this.DockOf("B"));
    }

    [TestMethod]
    public void Move_TheDockAtTheNewPlaceIsInUse()
    {
        this.Docker.Use(this.DockOf("C"));

        this.workspace.Move(AnchorPosition.Top, "A");

        this.ShouldBeInUse("A");
    }

    [TestMethod]
    public void Show_TheDockOfThePanelIsInUse()
    {
        this.Docker.Use(this.DockOf("C"));

        _ = this.Docker.ShowAsync(this.workspace["B"]);

        this.ShouldBeInUse("B");
    }

    [TestMethod]
    public void Close_OneOfSeveral_TheDockStaysInUse()
    {
        this.Docker.Use(this.DockOf("A"));

        this.Docker.Close(this.workspace["A"]);

        this.ShouldBeInUse("B");
    }

    [TestMethod]
    public void Minimize_NoneIsInUse()
    {
        this.Docker.Use(this.DockOf("C"));

        this.Docker.MinimizeDock(this.DockOf("C"));

        _ = this.Docker.DockInUse.Should().BeNull();
    }

    [TestMethod]
    public async Task ClosedWindow_NoneIsInUse()
    {
        _ = await this.workspace.FloatAsync("C").ConfigureAwait(false);

        this.Docker.Close(this.workspace["C"]);

        _ = this.Docker.DockInUse.Should().BeNull();
    }

    [TestMethod]
    public void Panels_OnlyTheOneOfTheDockInUseSaysSo()
    {
        using var first = new ActiveModel(this.DockOf("A"));
        using var second = new ActiveModel(this.DockOf("C"));

        this.Docker.Use(this.DockOf("A"));
        this.Docker.Use(this.DockOf("C"));

        _ = first.Model.IsInUse.Should().BeFalse();
        _ = second.Model.IsInUse.Should().BeTrue();
    }

    [TestMethod]
    public void PanelThatWasAway_KnowsWhetherItsDockIsInUse()
    {
        using var panel = new ActiveModel(this.DockOf("A"));
        panel.Model.IsActive = false;
        this.Docker.Use(this.DockOf("A"));

        panel.Model.IsActive = true;

        _ = panel.Model.IsInUse.Should().BeTrue();
    }

    private IDock DockOf(string id) => this.workspace[id].Owner!;

    private void Drop(string id, string onto)
        => _ = this.Docker.Attach(new DragEnd(this.workspace[id], this.Docker.HostOf(this.DockOf(onto)), this.DockOf(onto))).Should().BeTrue();

    private void ShouldBeInUse(string id) => _ = this.Docker.DockInUse.Should().NotBeNull().And.Be(this.DockOf(id));

    private sealed class ActiveModel(IDock dock) : IDisposable
    {
        public DockPanelViewModel Model { get; } = new(dock) { IsActive = true };

        public void Dispose() => this.Model.IsActive = false;
    }
}
