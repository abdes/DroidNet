// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>The diagnostic of a problem, which its row shows when it is expanded.</summary>
/// <remarks>What the engine, the cook or a checker reports is shown whole and word for word, with its code and its place:
/// the panel gives it a font and a frame, and never rewords, shortens or leaves out any of it.</remarks>
/// <param name="Text">The diagnostic, as its producer renders it.</param>
/// <param name="Explanation">What it means and how to resolve it; empty when the producer does not say.</param>
public sealed record ProblemDiagnostic(string Text, string Explanation)
{
    /// <summary>Gets a value indicating whether there is an explanation to show.</summary>
    public bool HasExplanation => this.Explanation.Length != 0;

    /// <summary>Gets the diagnostic of a problem.</summary>
    /// <param name="problem">The problem.</param>
    /// <returns>The diagnostic.</returns>
    public static ProblemDiagnostic Of(AssetProblem problem)
    {
        ArgumentNullException.ThrowIfNull(problem);
        return new(ProblemReport.DiagnosticOf(problem), problem.Explanation ?? string.Empty);
    }
}
