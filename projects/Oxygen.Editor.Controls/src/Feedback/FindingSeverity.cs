// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Controls.Feedback;

/// <summary>How serious a finding is: a <see cref="DiagnosticCard"/> shows it with its background, an
/// <see cref="IssueRow"/> with its icon.</summary>
public enum FindingSeverity
{
    /// <summary>Something worth knowing.</summary>
    Informational,

    /// <summary>Something that will not be as authored.</summary>
    Warning,

    /// <summary>Something that fails.</summary>
    Error,
}
