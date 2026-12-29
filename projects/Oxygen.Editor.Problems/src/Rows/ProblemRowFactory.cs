// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>Decides which problems have one cause, and creates the row that stands for a cause.</summary>
/// <param name="session">The project session.</param>
/// <param name="codeEditor">Opens a file at a line.</param>
/// <param name="runtime">Finds the node a problem of the running scene names.</param>
/// <param name="nodes">Shows that node.</param>
/// <param name="cookIssues">Shows what a cook's problem names.</param>
/// <param name="retarget">Repairs references to a missing asset.</param>
/// <param name="repairs">Repairs models.</param>
/// <param name="outcome">Where the rows say what their actions did.</param>
/// <param name="desktop">The clipboard.</param>
public sealed class ProblemRowFactory(
    IProjectSession session,
    ICodeEditorService codeEditor,
    IRuntimeProblemSource runtime,
    IRuntimeProblemNodes nodes,
    ICookIssueReveal cookIssues,
    RetargetServices retarget,
    ModelRepairs repairs,
    ProblemOutcome outcome,
    IDesktopIntegration desktop)
{
    private const string NodeTarget = "NodeId";

    /// <summary>Gets what problems with the same cause have in common.</summary>
    /// <param name="problem">The problem.</param>
    /// <returns>The key of its cause; the problem itself when it is its own.</returns>
    public static object CauseOf(AssetProblem problem)
        => problem switch
        {
            UnresolvedReferenceProblem { Reference: var reference } => (reference.Written, reference.Resolved, reference.Code),
            _ when ModelsToReimportRow.IsFor(problem) => typeof(ModelsToReimportRow),
            _ => problem,
        };

    /// <summary>Creates the row of the problems of one cause.</summary>
    /// <param name="problems">The problems; at least one.</param>
    /// <returns>The row.</returns>
    public ProblemRow Create(IReadOnlyList<AssetProblem> problems)
    {
        ArgumentNullException.ThrowIfNull(problems);
        return problems[0] switch
        {
            UnresolvedReferenceProblem => new ReferenceProblemRow([.. problems.Cast<UnresolvedReferenceProblem>()], retarget, session, outcome, desktop),
            var problem when ModelsToReimportRow.IsFor(problem) => new ModelsToReimportRow(problems, repairs, outcome, desktop),
            UnreadableModelRecordProblem lost => new LostModelSettingsRow(lost, repairs, outcome, desktop),
            var problem => new LocatedProblemRow(problem, this.OpenerOf(problem), this.SceneRevealOf(problem), outcome, desktop),
        };
    }

    // A cook's problem names a scene file, which is not code; a problem of the running scene may name no file of the project.
    private Func<Task>? OpenerOf(AssetProblem problem)
        => problem is not CookProblem && problem.File is { } file && Path.IsPathFullyQualified(file)
            ? () => codeEditor.OpenAsync(file, problem.Line, problem.Column)
            : null;

    private Func<Task<bool>>? SceneRevealOf(AssetProblem problem)
        => problem switch
        {
            RuntimeScriptProblem { SlotNode: not null } script when runtime.NodeOf(script) is not null => () => nodes.SelectAsync(script),
            CookProblem { Issue: var issue } when issue.SuggestedAction?.Payload.ContainsKey(NodeTarget) == true => () => cookIssues.RevealAsync(issue),
            _ => null,
        };
}
