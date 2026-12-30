// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Demo.Workspace;

/// <summary>
/// Short ways to fill a docker.
/// </summary>
internal static class DockerExtensions
{
    /// <summary>
    /// Gives the document its place.
    /// </summary>
    /// <param name="docker">The docker.</param>
    public static void DockDocument(this Docker docker)
        => WithAnchor(AnchorPosition.Center, relativeTo: null, anchor => docker.Dock(docker.CreateDock<CenterDock>(), anchor));

    /// <summary>
    /// Shows a panel that has no place yet.
    /// </summary>
    /// <param name="docker">The docker.</param>
    /// <param name="panel">The panel.</param>
    /// <param name="position">The edge, or the side of the other panel.</param>
    /// <param name="relativeTo">The other panel, or <see langword="null"/> for an edge.</param>
    public static void ShowAt(this Docker docker, IDockable panel, AnchorPosition position, IDockable? relativeTo = null)
        => WithAnchor(position, relativeTo, anchor => _ = docker.ShowAsync(panel, anchor));

    // The docker owns an anchor when all went well.
    private static void WithAnchor(AnchorPosition position, IDockable? relativeTo, Action<Anchor> use)
    {
        var anchor = new Anchor(position, relativeTo);
        try
        {
            use(anchor);
            anchor = null;
        }
        finally
        {
            anchor?.Dispose();
        }
    }
}
