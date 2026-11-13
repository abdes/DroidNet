// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using Oxygen.Managed.Assets.Testing;

namespace Oxygen.Editor.Models.Testing;

/// <summary>
/// The one writer, in the editor's tests, of what a model import establishes: the update the engine reports for a model
/// and a record takes with <see cref="ModelImportSettings.WithImportUpdate"/>.
/// </summary>
/// <remarks>
/// A test names the geometries, surfaces and nodes the import established; the shape of the update and the surface
/// provenance version are the engine's, decided here.
/// </remarks>
public sealed class ModelImportUpdate
{
    private readonly JsonArray geometries = [];
    private readonly JsonArray nodes = [];
    private readonly byte[] source;

    /// <summary>Initializes a new instance of the <see cref="ModelImportUpdate"/> class.</summary>
    /// <param name="source">The bytes of the primary source file the import read.</param>
    public ModelImportUpdate(byte[] source)
    {
        ArgumentNullException.ThrowIfNull(source);
        this.source = source;
    }

    /// <summary>Gets the update, as the engine reports it.</summary>
    public JsonElement Element => JsonSerializer.SerializeToElement(new JsonObject
    {
        ["surface_provenance"] = new JsonObject
        {
            ["schema_version"] = EngineSchemaVersions.SurfaceProvenance,
            ["geometries"] = this.geometries.DeepClone(),
        },
        ["published_nodes"] = this.nodes.DeepClone(),
        ["source_fingerprint"] = new JsonObject
        {
            ["size"] = this.source.Length,
            ["sha256"] = Convert.ToHexStringLower(SHA256.HashData(this.source)),
            ["files"] = new JsonArray(),
        },
    });

    /// <summary>Adds a node the import published.</summary>
    /// <param name="anchor">The node's anchor in the source.</param>
    /// <param name="nodeId">The node's ID.</param>
    /// <returns>This update.</returns>
    public ModelImportUpdate Node(string anchor, Guid nodeId)
    {
        this.nodes.Add(new JsonObject { ["anchor"] = anchor, ["node_id"] = nodeId.ToString("D") });
        return this;
    }

    /// <summary>Adds a geometry the import emitted, with one LOD whose submesh <c>i</c> is surface <c>i</c>.</summary>
    /// <param name="key">The geometry's asset key.</param>
    /// <param name="anchor">The geometry's anchor in the source.</param>
    /// <param name="surfaces">Each surface's ID, display name, which is also its declaration key, and default material key.</param>
    /// <returns>This update.</returns>
    public ModelImportUpdate Geometry(Guid key, string anchor, params (Guid Id, string Name, Guid DefaultMaterial)[] surfaces)
    {
        ArgumentNullException.ThrowIfNull(anchor);
        ArgumentNullException.ThrowIfNull(surfaces);
        this.geometries.Add(new JsonObject
        {
            ["geometry_asset_key"] = key.ToString("D"),
            ["source_geometry_anchor"] = anchor,
            ["layout_revision"] = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(anchor))),
            ["surfaces"] = new JsonArray([.. surfaces.Select(static (surface, index) => (JsonNode)new JsonObject
            {
                ["surface_id"] = surface.Id.ToString("D"),
                ["display_name"] = surface.Name,
                ["bindings"] = new JsonArray(new JsonObject { ["lod_index"] = 0, ["submesh_index"] = index, ["default_material_key"] = surface.DefaultMaterial.ToString("D") }),
            })]),
            ["allocations"] = new JsonArray([.. surfaces.Select(static surface => (JsonNode)new JsonObject { ["declaration_key"] = surface.Name, ["surface_id"] = surface.Id.ToString("D") })]),
        });
        return this;
    }
}
