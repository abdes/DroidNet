// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>What PakTool's report says of a build.</summary>
/// <param name="AssetsProcessed">The assets the pak holds.</param>
/// <param name="ResourcesProcessed">The resources the pak holds.</param>
/// <param name="SizeBytes">The pak's size, when it was written.</param>
/// <param name="DependencyPaks">The dependency paks PakTool resolved references into, lowest first.</param>
public sealed record PakBuildSummary(long AssetsProcessed, long ResourcesProcessed, long? SizeBytes, IReadOnlyList<string> DependencyPaks);
