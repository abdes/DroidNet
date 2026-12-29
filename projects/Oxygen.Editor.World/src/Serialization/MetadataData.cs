// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.World.Serialization;

/// <summary>
/// Data transfer object for a node's metadata component. Its <see cref="NamedData.Name"/> is the node's name.
/// </summary>
public record MetadataData : ComponentData
{
    /// <summary>What the component's type is called in a scene document.</summary>
    public const string Discriminator = "Metadata";
}
