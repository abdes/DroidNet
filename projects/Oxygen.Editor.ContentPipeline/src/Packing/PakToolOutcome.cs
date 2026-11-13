// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>What one PakTool build report says.</summary>
/// <param name="Published">Whether the pak was published.</param>
/// <param name="Diagnostics">The builder's diagnostics, the command's error and the publication issues.</param>
/// <param name="Summary">The build's summary.</param>
internal sealed record PakToolOutcome(bool Published, IReadOnlyList<DiagnosticRecord> Diagnostics, PakBuildSummary Summary);
