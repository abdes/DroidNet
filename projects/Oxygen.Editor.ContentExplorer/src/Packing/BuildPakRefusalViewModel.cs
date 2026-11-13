// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Packing;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>
/// The refusal of a pak build, shown before anything runs: every library that is not a usable library pak, with the
/// code and reason of each.
/// </summary>
/// <param name="projectName">The project.</param>
/// <param name="refusals">The libraries that refuse the build, in priority order.</param>
public sealed class BuildPakRefusalViewModel(string projectName, IReadOnlyList<PakLibraryRefusal> refusals)
{
    /// <summary>Gets the project.</summary>
    public string ProjectName { get; } = projectName;

    /// <summary>Gets the libraries that refuse the build.</summary>
    public IReadOnlyList<BuildPakRefusalItem> Libraries { get; } = [.. refusals.Select(static refusal => new BuildPakRefusalItem(refusal))];
}
