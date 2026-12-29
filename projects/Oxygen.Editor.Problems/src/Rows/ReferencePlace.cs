// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Relocation;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>One place that uses a missing asset, which can be given another asset on its own.</summary>
/// <param name="Reference">The reference.</param>
/// <param name="Retarget">Rewrites this reference alone.</param>
public sealed record ReferencePlace(UnresolvedReference Reference, ReferenceRetarget Retarget)
{
    /// <summary>Gets the name of the asset that holds the reference, such as a scene's.</summary>
    public string AssetName => RelocationPaths.GetDisplayName(this.Reference.File.Name);

    /// <summary>Gets the name of what uses the missing asset: a node of the scene, or the asset itself.</summary>
    public string Name => this.Reference.Owner ?? this.AssetName;

    /// <summary>Gets where that is; empty when it is the asset itself.</summary>
    public string Location => this.Reference.Owner is null ? string.Empty : this.AssetName;

    /// <summary>Gets a value indicating whether there is a location to show.</summary>
    public bool HasLocation => this.Location.Length != 0;
}
