// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Testing;

/// <summary>A diagnostic of a PakTool build report.</summary>
/// <param name="Severity">The severity: <c>info</c>, <c>warning</c> or <c>error</c>.</param>
/// <param name="Code">PakTool's code.</param>
/// <param name="Message">The message.</param>
/// <param name="Phase">The build phase that reported it.</param>
public sealed record PakToolDiagnostic(string Severity, string Code, string Message, string Phase = "planning")
{
    /// <summary>Gets the file the diagnostic names, when it names one.</summary>
    public string? Path { get; init; }
}
