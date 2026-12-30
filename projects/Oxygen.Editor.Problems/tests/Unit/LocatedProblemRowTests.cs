// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Problems.Unit.Tests.TestSupport;
using Oxygen.Editor.Scripting;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems.Unit.Tests;

/// <summary>A problem at a place leads to it: a file opens at the line, a node is shown in its scene.</summary>
[TestClass]
internal sealed class LocatedProblemRowTests : IDisposable
{
    private const string MovePath = @"C:\Project\Content\Player\move.lua";
    private const string Excerpt = "   |\n12 | local gap = target.position\n   |             ^^^^^^ this can be nil";

    private readonly ProblemsPanel panel = new();

    /// <inheritdoc/>
    public void Dispose() => this.panel.Dispose();

    [TestMethod]
    public async Task Open_GoesToTheLine()
    {
        _ = this.panel.Report(ScriptError());
        var row = this.panel.Row<LocatedProblemRow>();

        await row.OpenCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        this.panel.CodeEditor.Verify(static editor => editor.OpenAsync(MovePath, 12, 3), Times.Once);
        _ = row.CanShowInScene.Should().BeFalse("the problem names no node");
    }

    [TestMethod]
    public void WhatTheEngineReports_IsShownWordForWordAndWhole()
    {
        var problem = ScriptError();
        _ = this.panel.Report(problem);
        var row = this.panel.Row<LocatedProblemRow>();

        _ = row.Message.Should().Be(problem.Message);
        var details = row.Details.Should().BeOfType<ProblemDiagnostic>().Subject;
        _ = details.Text.Should().Be(problem.Rendered);
        _ = details.Explanation.Should().Be(problem.Explanation);
    }

    [TestMethod]
    public void ADiagnosticWithoutARendering_ShowsItsCodeAndPlaceToo()
    {
        var problem = new AssetProblem(DiagnosticSeverity.Error, "OXE.INPUT.ActionUndeclared", "The source declares no action 'Boost'.") { File = @"C:\Project\Content\Player.input.json", Line = 13, Column = 21 };
        _ = this.panel.Report(problem);

        var details = this.panel.Row<LocatedProblemRow>().Details.Should().BeOfType<ProblemDiagnostic>().Subject;

        _ = details.Text.Should().Contain(problem.Code).And.Contain(problem.Message).And.Contain(problem.File + ":13:21");
    }

    [TestMethod]
    public void CopyDetails_CopiesWhatTheRowLeavesOut()
    {
        _ = this.panel.Report(ScriptError());

        this.panel.Row<LocatedProblemRow>().CopyDetailsCommand.Execute(parameter: null);

        this.panel.Desktop.Verify(static desktop => desktop.CopyText(It.Is<string>(static text => text.Contains("S0503", StringComparison.Ordinal) && text.Contains(MovePath, StringComparison.Ordinal))), Times.Once);
    }

    [TestMethod]
    public async Task ShowInScene_OfTheRunningScene_SelectsTheNode()
    {
        var problem = new RuntimeScriptProblem(DiagnosticSeverity.Error, "S0701", "attempt to index nil", "rendered") { SlotNode = "Player", SlotIndex = 0 };
        _ = this.panel.Follow(this.panel.Runtime);
        this.panel.Runtime.Report(problem);
        var row = this.panel.Row<LocatedProblemRow>();

        _ = row.CanOpen.Should().BeFalse("the problem names no project file");
        await row.ShowInSceneCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        _ = this.panel.Runtime.Selected.Should().Equal(problem);
    }

    [TestMethod]
    public async Task ShowInScene_OfACook_FollowsTheIssue_AndSaysWhenTheNodeIsGone()
    {
        var issue = new DiagnosticRecord
        {
            OperationId = Guid.NewGuid(),
            Domain = FailureDomain.AssetImport,
            Severity = DiagnosticSeverity.Warning,
            Code = KeptChangeDiagnostics.InstanceOverrideNodeMissing,
            Message = "Kept change of 'Body/Door_FL' in the instance under 'Car': it has no effect until it resolves",
            AffectedPath = @"C:\Project\Content\Harbor.oscene.json",
            SuggestedAction = new PrimaryAction
            {
                ActionId = "Cook.GoToProperty",
                Label = "Go to kept changes",
                Kind = PrimaryActionKind.Custom,
                Payload = new Dictionary<string, string>(StringComparer.Ordinal) { ["NodeId"] = NodeId.New().ToString(), ["PropertyPath"] = KeptChangeDiagnostics.PropertyPath },
            },
        };
        _ = this.panel.CookIssues.Setup(target => target.RevealAsync(issue)).ReturnsAsync(value: false);
        _ = this.panel.Report(new CookProblem(issue));
        var row = this.panel.Row<LocatedProblemRow>();

        _ = row.CanOpen.Should().BeFalse("a scene file is no code to open");
        await row.ShowInSceneCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        this.panel.CookIssues.Verify(target => target.RevealAsync(issue), Times.Once);
        _ = this.panel.Model.Outcome.HasText.Should().BeTrue();
    }

    private static ScriptProblem ScriptError()
        => new(DiagnosticSeverity.Error, "S0503", "key 'fnd_one' not found", $"error[S0503]: key 'fnd_one' not found\n  --> {MovePath}:12:3\n{Excerpt}\n")
        {
            File = MovePath,
            Line = 12,
            Column = 3,
            Explanation = "explanation",
        };
}
