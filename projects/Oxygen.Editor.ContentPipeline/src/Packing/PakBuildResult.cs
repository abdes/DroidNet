// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>How a pak build ended.</summary>
/// <param name="OperationId">The operation: the pak run, the cook that stopped it, or the refused request.</param>
/// <param name="Status">The outcome.</param>
/// <param name="Diagnostics">The refusals, PakTool's findings, or why the build stopped.</param>
public sealed record PakBuildResult(Guid OperationId, OperationStatus Status, IReadOnlyList<DiagnosticRecord> Diagnostics)
{
    /// <summary>Gets the cook that ran before packing, when it ran.</summary>
    public ContentCookResult? Cook { get; init; }

    /// <summary>Gets the pak PakTool published, when it published one.</summary>
    public FileSystemPath? Pak { get; init; }

    /// <summary>Gets the identity the project keeps after a published build.</summary>
    public PakIdentity? Identity { get; init; }

    /// <summary>Gets what PakTool reported of the build, when it wrote a report.</summary>
    public PakBuildSummary? Summary { get; init; }

    /// <summary>Gets a value indicating whether the pak was published.</summary>
    public bool IsPublished => this.Pak is not null;
}
