// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.Problems.Unit.Tests.TestSupport;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems.Unit.Tests;

/// <summary>The Problems tab shows the counts, and the panel comes forward for a runtime error and for a requested problem.</summary>
[TestClass]
internal sealed partial class ProblemsPresenterTests : IDisposable
{
    private readonly ProblemsPanel panel = new();
    private readonly Mock<IPlacementService> placement = new();

    public ProblemsPresenterTests()
    {
        _ = this.panel.Follow(this.panel.Runtime);
    }

    /// <inheritdoc/>
    public void Dispose() => this.panel.Dispose();

    /// <summary>The tab shows the title at once, and the title again as the counts change.</summary>
    [TestMethod]
    public void TabTitleFollowsTheCounts()
    {
        using var presenter = this.CreatePresenter();

        this.panel.Runtime.Report(Error());

        this.placement.Verify(service => service.SetPanelTitle(ProblemsModule.PanelId, "Problems"), Times.Once);
        this.placement.Verify(service => service.SetPanelTitle(ProblemsModule.PanelId, ProblemsViewModel.FormatTitle(errors: 1, warnings: 0)), Times.Once);
    }

    /// <summary>A runtime error brings the panel forward once; a warning does not.</summary>
    [TestMethod]
    public void RuntimeErrorBringsThePanelForwardButAWarningDoesNot()
    {
        using var presenter = this.CreatePresenter();

        this.panel.Runtime.Report(new RuntimeScriptProblem(DiagnosticSeverity.Warning, "OXE.PLAY.SCENE_ISSUE", "unsupported record", "rendered"));
        this.placement.Verify(service => service.ShowPanelAsync(ProblemsModule.PanelId, It.IsAny<WindowPlacement>()), Times.Never);

        this.panel.Runtime.Report(Error());

        this.placement.Verify(service => service.ShowPanelAsync(ProblemsModule.PanelId, It.IsAny<WindowPlacement>()), Times.Once);
    }

    /// <summary>A request to show a problem asks for its row and brings the panel forward.</summary>
    /// <returns>A task that completes when the problem was shown.</returns>
    [TestMethod]
    public async Task RequestedProblemIsShown()
    {
        using var presenter = this.CreatePresenter();
        var problem = Error();
        this.panel.Runtime.Report(problem);
        this.placement.Invocations.Clear();
        _ = this.placement.Setup(service => service.ShowPanelAsync(ProblemsModule.PanelId, It.IsAny<WindowPlacement>())).ReturnsAsync(value: true);

        var shown = await presenter.RevealAsync(problem).ConfigureAwait(false);

        _ = shown.Should().BeTrue();
        _ = this.panel.Model.Requested!.Problems.Should().Equal(problem);
        this.placement.Verify(service => service.ShowPanelAsync(ProblemsModule.PanelId, It.IsAny<WindowPlacement>()), Times.Once);
    }

    /// <summary>A disposed presenter no longer follows the panel's counts or the running scene's errors.</summary>
    [TestMethod]
    public void DisposedPresenterNoLongerFollows()
    {
        var presenter = this.CreatePresenter();
        presenter.Dispose();
        this.placement.Invocations.Clear();

        this.panel.Runtime.Report(Error());

        this.placement.VerifyNoOtherCalls();
    }

    private static RuntimeScriptProblem Error()
        => new(DiagnosticSeverity.Error, "S0701", "attempt to index nil", "rendered") { Line = 9, SlotNode = "Player", SlotIndex = 0 };

    private ProblemsPresenter CreatePresenter()
        => new(this.panel.Model, this.placement.Object, this.panel.Runtime);
}
