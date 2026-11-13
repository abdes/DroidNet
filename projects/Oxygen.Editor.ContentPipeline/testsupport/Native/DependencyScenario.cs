// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using Oxygen.Editor.World;
using Oxygen.Editor.World.Components;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.TestSupport;

internal static class DependencyScenario
{
    /// <summary>The identity of the geometry <see cref="WriteAuthoredGeometry"/> writes.</summary>
    internal const string AuthoredGeometry = "/Content/Geometry/AuthoredCube.ogeo";

    /// <summary>The material the authored geometry's one submesh uses.</summary>
    internal const string AuthoredGeometryMaterial = "/Content/Materials/Red.omat";

    internal static void AddGeometryNode(CookWorkspace workspace, AssetPath asset, string name)
    {
        var node = new SceneNode(workspace.Scene, name);
        _ = node.AddComponent(new GeometryComponent { Name = "Geometry", Geometry = asset });
        workspace.Scene.RootNodes.Add(node);
    }

    /// <summary>Writes a procedural geometry authored in the project, whose one submesh uses <see cref="AuthoredGeometryMaterial"/>.</summary>
    /// <param name="workspace">The workspace.</param>
    /// <param name="withBuffer">Whether the geometry also names a buffer beside it.</param>
    /// <param name="material">The submesh's material; <see cref="AuthoredGeometryMaterial"/> when omitted.</param>
    /// <param name="identity">The geometry's identity, in a mount kept in a folder of the same name; <see cref="AuthoredGeometry"/> when omitted.</param>
    internal static void WriteAuthoredGeometry(CookWorkspace workspace, bool withBuffer, string material = AuthoredGeometryMaterial, string identity = AuthoredGeometry)
    {
        var document = AuthoredFiles.Geometry(identity).SubmeshMaterial(0, 0, material);
        if (withBuffer)
        {
            var folder = document.Identity.Parent!;
            workspace.WriteText(folder.VirtualPath[1..] + "/mesh.bin", "saved buffer bytes");
            _ = document.Append("/buffers", new JsonObject { ["source"] = "mesh.bin", ["virtual_path"] = document.Spell("/" + folder.Mount + "/Buffers/Mesh.obuf") });
        }

        workspace.Write(document);
    }
}
