// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;

namespace Oxygen.Editor.ContentPipeline.TestSupport;

/// <summary>Adds cooked and pak libraries to a test project the way a machine binds them: a declared placeholder and a <c>.mounts.json</c>.</summary>
internal static class ProjectLibraries
{
    /// <summary>Adds cooked folder libraries, replacing the libraries of the same names.</summary>
    /// <param name="context">The project.</param>
    /// <param name="libraries">Each library's mount name and absolute folder.</param>
    /// <returns>The project with the libraries bound.</returns>
    public static ProjectContext WithCookedLibraries(this ProjectContext context, params (string Name, string Folder)[] libraries)
        => With(context, MountKind.Cooked, libraries);

    /// <summary>Adds pak libraries, replacing the libraries of the same names.</summary>
    /// <param name="context">The project.</param>
    /// <param name="libraries">Each library's mount name and absolute pak file.</param>
    /// <returns>The project with the libraries bound.</returns>
    public static ProjectContext WithPakLibraries(this ProjectContext context, params (string Name, string File)[] libraries)
        => With(context, MountKind.Cooked, libraries);

    private static ProjectContext With(ProjectContext context, MountKind kind, (string Name, string Location)[] libraries)
    {
        var names = libraries.Select(static library => library.Name).ToHashSet(StringComparer.Ordinal);
        var declared = context.DeclaredMounts.Where(mount => !names.Contains(mount.Name))
            .Concat(libraries.Select(library => new ProjectMount(library.Name, kind))).ToArray();
        var bindings = context.CookedMounts.Where(mount => mount.BoundTo is not null && mount.DeclaredPath is null && !names.Contains(mount.Name)).Select(static mount => (mount.Name, Location: mount.Location!.FullPath))
            .Concat(libraries)
            .ToArray();
        _ = TestProject.BindMounts(context.FileSystem, context.ProjectRoot, bindings);
        var table = ProjectMounts.Resolve(context.FileSystem, context.ProjectRoot, declared);
        return context with { Mounts = table.Mounts, MountFindings = table.Findings };
    }
}
