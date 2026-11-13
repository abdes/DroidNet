// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Packing;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>Build pak: checks the libraries, asks for the output and content version, and builds the open project's pak.</summary>
public interface IBuildPakWorkflow
{
    /// <summary>Runs Build pak.</summary>
    /// <returns>How the build ended, or <see langword="null"/> when it did not start: refused, cancelled or a save declined.</returns>
    public Task<PakBuildResult?> BuildAsync();
}
