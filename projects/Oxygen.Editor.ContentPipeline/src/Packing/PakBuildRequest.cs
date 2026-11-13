// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>The two choices of a pak build: where the pak goes and its content version.</summary>
/// <param name="OutputPath">The absolute path of the pak; its catalog sidecar is written beside it.</param>
/// <param name="ContentVersion">The pak's content version.</param>
public sealed record PakBuildRequest(string OutputPath, ushort ContentVersion)
{
    /// <summary>Gets the path of the catalog sidecar PakTool publishes beside the pak.</summary>
    public string CatalogPath => Path.ChangeExtension(this.OutputPath, ".catalog.json");
}
