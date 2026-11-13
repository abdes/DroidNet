// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Packing;

namespace Oxygen.Editor.ContentPipeline.TestSupport;

/// <summary>Builds the workspace's pak as the editor's Build pak does.</summary>
internal sealed partial class CookWorkspace
{
    /// <summary>Creates the production pak build of this workspace, with the installed PakTool.</summary>
    /// <param name="pipeline">The pipeline that cooks the project before it is packed.</param>
    /// <returns>The pak build.</returns>
    public PakBuildService CreatePakBuild(IContentPipelineService pipeline)
        => new(this.Session, this.CookCoordinator, pipeline, this.Publication, this.EngineContent, new EngineContentPipelineToolLocator(), new ContentPipelineProcessRunner(), this.Manager);

    /// <summary>Cooks the project and packs it at its default output and next content version.</summary>
    /// <param name="pipeline">The pipeline that cooks the project.</param>
    /// <param name="token">Cancels the build.</param>
    /// <returns>How the build ended.</returns>
    public Task<PakBuildResult> BuildPakAsync(IContentPipelineService pipeline, CancellationToken token)
    {
        var build = this.CreatePakBuild(pipeline);
        return build.BuildAsync(build.GetDefaultRequest(this.Session.Context, this.Session.Settings), token);
    }
}
