// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Controls.Feedback;

/// <summary>Shows the severity of a diagnostic as a finding's.</summary>
public static class FindingSeverityExtensions
{
    /// <summary>Gets how a finding shows a diagnostic's severity.</summary>
    /// <param name="severity">The diagnostic's severity.</param>
    /// <returns>Error for an error and anything worse, warning for a warning, informational for the rest.</returns>
    public static FindingSeverity ToFindingSeverity(this DiagnosticSeverity severity)
        => severity switch
        {
            >= DiagnosticSeverity.Error => FindingSeverity.Error,
            DiagnosticSeverity.Warning => FindingSeverity.Warning,
            _ => FindingSeverity.Informational,
        };
}
