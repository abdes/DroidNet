// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
/// Checks a project's resolved mount table before a pak build: a shipped pak depends only on library paks, so a library
/// bound to a loose root or a <c>.cooked</c> folder refuses the build with <see cref="PakBuildDiagnosticCodes.DependencyNotPak"/>,
/// and an unbound, missing or invalid library refuses it with its own finding. PakTool cannot tell a loose library from a
/// missing one, so the editor names them before anything runs.
/// </summary>
public static class PakDependencyCheck
{
    /// <summary>The library name of the engine content pak.</summary>
    public const string EngineLibrary = "Engine";

    /// <summary>Checks the project's libraries.</summary>
    /// <param name="project">The project, with its resolved mount table.</param>
    /// <param name="enginePak">The engine content pak, the lowest dependency of every pak.</param>
    /// <returns>The dependency paks, lowest first, and the libraries that refuse the build.</returns>
    public static PakDependencies Check(ProjectContext project, FileSystemPath enginePak)
    {
        ArgumentNullException.ThrowIfNull(project);
        ArgumentNullException.ThrowIfNull(enginePak);
        var paks = ImmutableArray.CreateBuilder<PakDependency>();
        var refusals = ImmutableArray.CreateBuilder<PakLibraryRefusal>();
        paks.Add(new PakDependency(EngineLibrary, enginePak));

        // Cooked mounts are declared in their priority order, lowest first.
        foreach (var library in project.CookedMounts)
        {
            var isPak = library is { IsBound: true, Container: MountContainer.Pak };
            if (isPak)
            {
                paks.Add(new PakDependency(library.Name, library.Location!));
            }
            else
            {
                refusals.Add(Refusal(project, library));
            }
        }

        return new PakDependencies(paks.ToImmutable(), refusals.ToImmutable());
    }

    private static PakLibraryRefusal Refusal(ProjectContext project, ResolvedMount library)
    {
        var bound = library.BoundTo ?? library.Location;
        if (library.IsBound)
        {
            var isLibraryProject = library.Container == MountContainer.Generation;
            var reason = isLibraryProject ? PakLibraryRefusalReason.LibraryProject : PakLibraryRefusalReason.LooseRoot;
            var message = isLibraryProject
                ? $"Library '{library.Name}' is bound to a library project's .cooked folder; a shipped pak depends only on library paks."
                : $"Library '{library.Name}' is bound to a loose cooked root; a shipped pak depends only on library paks.";
            return new PakLibraryRefusal(library.Name, reason, bound, PakBuildDiagnosticCodes.DependencyNotPak, message);
        }

        // The table reports why every mount it could not bind is unusable.
        var finding = library.Findings.Concat(project.MountFindings.Where(finding => string.Equals(finding.Mount, library.Name, StringComparison.Ordinal)))
            .OrderByDescending(static finding => finding.IsError)
            .FirstOrDefault()
            ?? throw new InvalidOperationException($"The mount table reports no finding for the {library.State} library '{library.Name}'.");
        return new PakLibraryRefusal(library.Name, PakLibraryRefusalReason.Unavailable, bound, finding.Code, finding.Message);
    }
}
