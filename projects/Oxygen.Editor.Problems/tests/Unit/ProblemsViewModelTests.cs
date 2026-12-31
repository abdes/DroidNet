// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Oxygen.Editor.Input;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Problems.Unit.Tests.TestSupport;
using Oxygen.Editor.Scripting;
using Oxygen.Editor.Scripting.Testing;
using Oxygen.Managed.Assets.Authoring.Input;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems.Unit.Tests;

/// <summary>
/// The Problems panel follows every problem source: a row for each cause, the most serious first, counted in its title and
/// filters, and gone when fixed.
/// </summary>
[TestClass]
internal sealed class ProblemsViewModelTests : IDisposable
{
    private const string MovePath = @"C:\Project\Content\Player\move.lua";
    private const string JumpPath = @"C:\Project\Content\jump.lua";

    private readonly ProblemsPanel panel = new();

    /// <inheritdoc/>
    public void Dispose() => this.panel.Dispose();

    /// <summary>The filters are the user's; the filter of one file ends with the session.</summary>
    [TestMethod]
    public async Task Filters_AreAsTheUserLeftThem()
    {
        this.panel.Model.ShowsWarnings = false;
        this.panel.Model.ShowOnly(MovePath);
        await this.panel.States.FlushAsync().ConfigureAwait(false);

        using var next = new ProblemsPanel { Settings = this.panel.Settings };
        await next.Model.Loading.ConfigureAwait(false);

        _ = next.Model.ShowsErrors.Should().BeTrue();
        _ = next.Model.ShowsWarnings.Should().BeFalse();
        _ = next.Model.IsFiltered.Should().BeFalse();
    }

    [TestMethod]
    public void Rows_ListErrorsFirstThenByFileAndLine_WithCountsInTheTitle()
    {
        _ = this.panel.Report(Problem(DiagnosticSeverity.Warning, MovePath, 4), Problem(DiagnosticSeverity.Error, MovePath, 12), Problem(DiagnosticSeverity.Error, JumpPath, 20));

        var model = this.panel.Model;

        _ = model.Rows.Select(static row => (row.Problems[0].File, row.Problems[0].Line)).Should().Equal((JumpPath, 20), (MovePath, 12), (MovePath, 4));
        _ = model.Title.Should().Be(ProblemsViewModel.FormatTitle(errors: 2, warnings: 1));
        _ = (model.ErrorsLabel, model.WarningsLabel).Should().Be(("2 errors", "1 warning"));
    }

    [TestMethod]
    public void Rows_FixingTheFile_RemovesItsRow()
    {
        var source = this.panel.Report(Problem(DiagnosticSeverity.Error, MovePath, 12));
        _ = this.panel.Model.IsEmpty.Should().BeFalse();

        source.Set();

        _ = this.panel.Model.IsEmpty.Should().BeTrue();
        _ = this.panel.Model.Title.Should().Be(ProblemsViewModel.BaseTitle);
    }

    [TestMethod]
    public void Rows_AnUpdateOfAnotherFile_KeepsTheExpandedRow()
    {
        var move = Problem(DiagnosticSeverity.Error, MovePath, 12);
        var source = this.panel.Report(move);
        var row = this.panel.Model.Rows[0];
        row.IsExpanded = true;

        source.Set(Problem(DiagnosticSeverity.Error, JumpPath, 2), move);

        _ = this.panel.Model.Rows.Should().HaveCount(2).And.Contain(row);
        _ = row.IsExpanded.Should().BeTrue();
    }

    [TestMethod]
    public void Filters_HideASeverity_ButTheCountsStay()
    {
        _ = this.panel.Report(Problem(DiagnosticSeverity.Warning, MovePath, 4), Problem(DiagnosticSeverity.Error, MovePath, 12));
        var model = this.panel.Model;

        model.ShowsWarnings = false;

        _ = model.Rows.Should().ContainSingle().Which.Problems[0].Line.Should().Be(12);
        _ = model.WarningCount.Should().Be(1);

        model.ShowsErrors = false;

        _ = model.IsEmpty.Should().BeTrue();
        _ = model.EmptyText.Should().NotBe("No problems", "there are some, and the panel says that the filters hide them");
    }

    [TestMethod]
    public void ShowOnly_ListsOneFilesProblemsUntilShowAll()
    {
        _ = this.panel.Report(Problem(DiagnosticSeverity.Error, MovePath, 12), Problem(DiagnosticSeverity.Warning, JumpPath, 2));
        var model = this.panel.Model;

        model.ShowOnly(JumpPath);

        _ = model.Rows.Should().ContainSingle().Which.Problems[0].File.Should().Be(JumpPath);
        _ = model.FilterText.Should().Be("Only jump.lua");
        _ = (model.ErrorCount, model.WarningCount).Should().Be((1, 1), "the tab counts every file's problems");

        model.ShowAllCommand.Execute(parameter: null);

        _ = model.Rows.Should().HaveCount(2);
        _ = model.IsFiltered.Should().BeFalse();
    }

    [TestMethod]
    public void ShowOnly_AFileWithoutProblems_SaysSo()
    {
        _ = this.panel.Report(Problem(DiagnosticSeverity.Error, MovePath, 12));

        this.panel.Model.ShowOnly(@"C:\Project\Content\Car.glb");

        _ = this.panel.Model.IsEmpty.Should().BeTrue();
        _ = this.panel.Model.EmptyText.Should().Be("No problems in Car.glb");
    }

    [TestMethod]
    public void Request_AHiddenProblem_ListsAndExpandsIt()
    {
        var move = Problem(DiagnosticSeverity.Warning, MovePath, 4);
        _ = this.panel.Report(move);
        var model = this.panel.Model;
        model.ShowsWarnings = false;

        _ = model.Request(move).Should().BeTrue();

        _ = model.Requested!.Problems.Should().Equal(move);
        _ = model.Requested.IsExpanded.Should().BeTrue();
        _ = model.Request(Problem(DiagnosticSeverity.Error, JumpPath, 1)).Should().BeFalse("the panel does not know it");
    }

    /// <summary>The author may have scrolled away since; the view brings the row back when it hears of it again.</summary>
    [TestMethod]
    public void Request_TheSameProblemAgain_AsksForItsRowAgain()
    {
        var move = Problem(DiagnosticSeverity.Error, MovePath, 4);
        _ = this.panel.Report(move);
        var model = this.panel.Model;
        _ = model.Request(move);
        var requests = new List<ProblemRow?>();
        model.PropertyChanged += (_, args) =>
        {
            if (string.Equals(args.PropertyName, nameof(ProblemsViewModel.Requested), StringComparison.Ordinal))
            {
                requests.Add(model.Requested);
            }
        };

        _ = model.Request(move);

        _ = requests.Should().EndWith(model.Rows[0]);
    }

    [TestMethod]
    public void RuntimeProblems_ClearWithTheSession()
    {
        _ = this.panel.Follow(this.panel.Runtime);
        var model = this.panel.Model;

        this.panel.Runtime.Report(new RuntimeScriptProblem(DiagnosticSeverity.Error, "S0701", "attempt to index nil", "rendered") { File = MovePath, Line = 9 });
        _ = model.ErrorCount.Should().Be(1);

        this.panel.Runtime.Clear();

        _ = model.IsEmpty.Should().BeTrue();
    }

    [TestMethod]
    public void InputProblems_AppearInTheirFile()
    {
        var problem = new AssetProblem(DiagnosticSeverity.Error, InputSourceCodes.ActionUndeclared, "The source declares no action 'Boost'.")
        {
            File = @"C:\Project\Content\Input\Player.input.json",
            Line = 13,
            Column = 21,
        };
        _ = this.panel.Report(new InputProblem(problem, AssetPath.Parse("/Content/Input/Player.input")));

        var row = this.panel.Row<LocatedProblemRow>();

        _ = row.Message.Should().Be(problem.Message);
        _ = row.Caption.Should().Be("Player.input.json, line 13");
    }

    [TestMethod]
    public void CheckScripts_AnalyzesEveryScriptAgain()
    {
        var scripts = new FakeScripts();
        _ = this.panel.Follow(scripts);

        this.panel.Model.CheckScriptsCommand.Execute(parameter: null);

        _ = scripts.Refreshes.Should().Equal(true);
    }

    private static ScriptProblem Problem(DiagnosticSeverity severity, string path, int line)
        => new(severity, "S0503", "key 'fnd_one' not found", "rendered") { File = path, Line = line, Column = 3, Explanation = "explanation" };
}
