// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>Builds PakTool's <c>build</c> command line for a project's pak.</summary>
internal static class PakToolCommandLine
{
    /// <summary>Builds the arguments of one pak build.</summary>
    /// <param name="request">The output and content version.</param>
    /// <param name="sourceKey">The pak's source key.</param>
    /// <param name="looseSources">The project's published cooked roots.</param>
    /// <param name="dependencies">The dependency paks, lowest first.</param>
    /// <param name="mountsFile">The mounts file of the project's bound source mounts, which external scripts are sealed from.</param>
    /// <param name="reportPath">Where PakTool writes its build report.</param>
    /// <returns>The arguments, already split into tokens.</returns>
    public static IReadOnlyList<string> Build(
        PakBuildRequest request,
        Guid sourceKey,
        IEnumerable<FileSystemPath> looseSources,
        IEnumerable<PakDependency> dependencies,
        string mountsFile,
        string reportPath)
    {
        var arguments = new List<string> { "build" };
        foreach (var root in looseSources)
        {
            arguments.Add("--loose-source");
            arguments.Add(root.FullPath);
        }

        foreach (var dependency in dependencies)
        {
            arguments.Add("--dependency-pak");
            arguments.Add(dependency.Pak.FullPath);
        }

        // A script cooked with an external source stores its mount path; PakTool seals it from the bound folder. The file
        // is the whole table, so PakTool reads no .mounts.json of the project, whose library bindings are no source mounts.
        arguments.AddRange(
        [
            "--mounts", mountsFile,
            "--out", request.OutputPath,
            "--catalog-out", request.CatalogPath,
            "--content-version", request.ContentVersion.ToString(CultureInfo.InvariantCulture),
            "--source-key", sourceKey.ToString("D"),
            "--diagnostics-file", reportPath,
            "--quiet",
            "--no-color",
        ]);
        return arguments;
    }
}
