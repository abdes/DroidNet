// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using Oxygen.Editor.Scripting;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>The technical text of problems: their codes, files and positions.</summary>
public static class ProblemReport
{
    /// <summary>Gets everything known of several problems, one after the other, for a bug report.</summary>
    /// <param name="problems">The problems.</param>
    /// <returns>Each problem's diagnostic and explanation.</returns>
    public static string Of(IEnumerable<AssetProblem> problems)
        => string.Join(
            Environment.NewLine + Environment.NewLine,
            problems.Select(static problem => string.IsNullOrWhiteSpace(problem.Explanation) ? DiagnosticOf(problem) : DiagnosticOf(problem) + Environment.NewLine + problem.Explanation));

    /// <summary>Gets the diagnostic of a problem.</summary>
    /// <param name="problem">The problem.</param>
    /// <returns>A script's diagnostic exactly as the engine renders it; any other in the same layout.</returns>
    public static string DiagnosticOf(AssetProblem problem)
    {
        ArgumentNullException.ThrowIfNull(problem);
        if (problem is ScriptProblem script)
        {
            return script.Rendered;
        }

        var message = $"{KeywordOf(problem.Severity)}[{problem.Code}]: {problem.Message}";
        return problem.File is { } file ? message + Environment.NewLine + " --> " + file + PositionOf(problem) : message;
    }

    private static string PositionOf(AssetProblem problem)
        => problem.Line is { } line ? string.Create(CultureInfo.InvariantCulture, $":{line}:{problem.Column ?? 1}") : string.Empty;

    // The word the engine renders a diagnostic with.
    private static string KeywordOf(DiagnosticSeverity severity)
        => severity switch
        {
            >= DiagnosticSeverity.Error => "error",
            DiagnosticSeverity.Warning => "warning",
            _ => "note",
        };
}
