// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
/// Builds the open project's pak: it checks the mount table, cooks what changed, then packs the project's published cooked
/// content with PakTool, depending on the engine content pak and each library pak. The cook and the pak are two runs of
/// the Cooking panel.
/// </summary>
public interface IPakBuildService
{
    /// <summary>Checks a project's libraries before anything runs.</summary>
    /// <param name="project">The project.</param>
    /// <returns>The dependency paks, lowest first, or the libraries that refuse the build.</returns>
    public PakDependencies Check(ProjectContext project);

    /// <summary>Gets the request a build of the project starts from: its default output and its next content version.</summary>
    /// <param name="project">The project.</param>
    /// <param name="settings">The project's settings, which keep the content version of its last build.</param>
    /// <returns>The default request.</returns>
    public PakBuildRequest GetDefaultRequest(ProjectContext project, ProjectSettings settings);

    /// <summary>Builds the open project's pak.</summary>
    /// <param name="request">The output and content version.</param>
    /// <param name="cancellationToken">Cancels the build.</param>
    /// <returns>How the build ended; a refusal, a failed cook or a PakTool failure is a result, not an exception.</returns>
    public Task<PakBuildResult> BuildAsync(PakBuildRequest request, CancellationToken cancellationToken);
}
