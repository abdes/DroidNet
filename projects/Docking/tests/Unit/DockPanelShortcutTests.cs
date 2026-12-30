// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Tests.Mocks;
using Windows.System;

namespace DroidNet.Docking.Tests;

/// <summary>The keys that work in the dock that is in use.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory(nameof(DockPanelViewModel))]
public sealed class DockPanelShortcutTests : IDisposable
{
    private const VirtualKeyModifiers AltShift = VirtualKeyModifiers.Menu | VirtualKeyModifiers.Shift;

    private readonly TestWorkspace workspace = new();

    [TestCleanup]
    public void Dispose() => this.workspace.Dispose();

    [TestMethod]
    [DataRow("A", VirtualKey.PageDown, "B")]
    [DataRow("C", VirtualKey.PageDown, "A")]
    [DataRow("B", VirtualKey.PageUp, "A")]
    [DataRow("A", VirtualKey.PageUp, "C")]
    public void CtrlPage_ShowsTheTabBeside(string shown, VirtualKey key, string expected)
    {
        var dock = this.workspace.Dock(AnchorPosition.Bottom, "A", "B", "C");
        _ = this.workspace.Docker.ShowAsync(this.workspace[shown]);

        _ = new DockPanelViewModel(dock).HandleShortcut(key, VirtualKeyModifiers.Control).Should().BeTrue();

        _ = dock.ActiveDockable.Should().Be(this.workspace[expected]);
    }

    [TestMethod]
    public void CtrlPage_WithOnePanel_IsLeftToOthers()
    {
        var dock = this.workspace.Dock(AnchorPosition.Bottom, "A");

        _ = new DockPanelViewModel(dock).HandleShortcut(VirtualKey.PageDown, VirtualKeyModifiers.Control).Should().BeFalse();
    }

    [TestMethod]
    public void ShiftEscape_ClosesTheTabThatShows()
    {
        var dock = this.workspace.Dock(AnchorPosition.Bottom, "A", "B");
        _ = this.workspace.Docker.ShowAsync(this.workspace["A"]);

        _ = new DockPanelViewModel(dock).HandleShortcut(VirtualKey.Escape, VirtualKeyModifiers.Shift).Should().BeTrue();

        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B");
    }

    [TestMethod]
    public void AltEnter_FloatsTheTabThatShowsAndPutsItBack()
    {
        var dock = this.workspace.Dock(AnchorPosition.Bottom, "A", "B");
        _ = this.workspace.Docker.ShowAsync(this.workspace["A"]);

        _ = new DockPanelViewModel(dock).HandleShortcut(VirtualKey.Enter, VirtualKeyModifiers.Menu).Should().BeTrue();
        _ = this.workspace["A"].Owner!.State.Should().Be(DockingState.Floating);
        _ = this.workspace.Describe().Should().Be("Bottom:(A)|B");

        _ = new DockPanelViewModel(this.workspace["A"].Owner!).HandleShortcut(VirtualKey.Enter, VirtualKeyModifiers.Menu).Should().BeTrue();
        _ = this.workspace.Describe().Should().Be("Bottom:A|B");
    }

    [TestMethod]
    public void AltEnter_WhereNothingCanFloat_IsLeftToOthers()
    {
        this.workspace.Host.CanCreateHost = false;
        var dock = this.workspace.Dock(AnchorPosition.Bottom, "A");

        _ = new DockPanelViewModel(dock).HandleShortcut(VirtualKey.Enter, VirtualKeyModifiers.Menu).Should().BeFalse();
    }

    [TestMethod]
    public async Task AltShiftEnter_PutsAllFloatingPanelsBack()
    {
        _ = this.workspace.Dock(AnchorPosition.Bottom, "A", "B");
        _ = this.workspace.Dock(AnchorPosition.Left, "C");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(false);
        _ = await this.workspace.FloatAsync("C").ConfigureAwait(false);

        _ = new DockPanelViewModel(this.workspace["C"].Owner!).HandleShortcut(VirtualKey.Enter, AltShift).Should().BeTrue();

        _ = this.workspace.Docker.DescribeLayout().Floating.Should().BeEmpty();
        _ = this.workspace.Describe().Should().NotContain("(");
        _ = this.workspace.Host.Created.Should().OnlyContain(host => host.IsClosed);
    }

    [TestMethod]
    public async Task HostMovedByAPerson_TellsThatTheLayoutIsDifferent()
    {
        _ = this.workspace.Dock(AnchorPosition.Bottom, "A");
        _ = await this.workspace.FloatAsync("A").ConfigureAwait(false);
        List<LayoutChangeReason> reasons = [];
        this.workspace.Docker.LayoutChanged += (_, args) => reasons.Add(args.Reason);

        this.workspace.Host.Created[0].MoveByPerson("elsewhere");

        _ = reasons.Should().Equal(LayoutChangeReason.Placement);
        _ = this.workspace.Docker.DescribeLayout().Floating[0].Host.Should().Be("elsewhere");
    }
}
