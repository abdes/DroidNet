// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Testing;

/// <summary>What a PakTool build report says; <see cref="PakToolReports.Write"/> writes it in the current schema.</summary>
/// <param name="OutputPath">The pak's final path.</param>
/// <param name="ExitCode">PakTool's exit code; a build succeeds and publishes with exit code 0.</param>
public sealed record PakToolReport(string OutputPath, int ExitCode)
{
    /// <summary>Gets the builder's diagnostics.</summary>
    public IReadOnlyList<PakToolDiagnostic> Diagnostics { get; init; } = [];

    /// <summary>Gets the command's own failure: its code, message and path; none when it did not fail outside the builder.</summary>
    public (string Code, string Message, string? Path)? Error { get; init; }

    /// <summary>Gets the failed rollback steps of the publication.</summary>
    public IReadOnlyList<(string Code, string Message)> PublicationIssues { get; init; } = [];

    /// <summary>Gets the dependency paks of the request, lowest first.</summary>
    public IReadOnlyList<string> DependencyPaks { get; init; } = [];

    /// <summary>Gets the content version of the request.</summary>
    public ushort ContentVersion { get; init; } = 1;

    /// <summary>Gets the assets the pak holds.</summary>
    public long Assets { get; init; }

    /// <summary>Gets the pak's size, when it was written.</summary>
    public long? SizeBytes { get; init; }

    /// <summary>Gets the command the report describes.</summary>
    public string Command { get; init; } = "build";
}
