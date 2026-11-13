// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline;

/// <summary>
/// Repository-local locator for Oxygen Engine content-pipeline tools.
/// </summary>
public sealed class EngineContentPipelineToolLocator : IEngineContentPipelineToolLocator
{
    private const string ImportToolExecutableName = "Oxygen.Cooker.ImportTool.exe";
    private const string ImportToolEnvironmentVariable = "OXYGEN_IMPORT_TOOL";
    private const string PakToolExecutableName = "Oxygen.Cooker.PakTool.exe";
    private const string PakToolEnvironmentVariable = "OXYGEN_PAK_TOOL";

    /// <inheritdoc />
    public string GetImportToolPath() => Locate(ImportToolExecutableName, ImportToolEnvironmentVariable);

    /// <inheritdoc />
    public string GetPakToolPath() => Locate(PakToolExecutableName, PakToolEnvironmentVariable);

    private static string Locate(string executableName, string environmentVariable)
    {
        var fromEnvironment = Environment.GetEnvironmentVariable(environmentVariable);
        if (!string.IsNullOrWhiteSpace(fromEnvironment) && File.Exists(fromEnvironment))
        {
            return fromEnvironment;
        }

        foreach (var candidate in EnumerateCandidates(executableName))
        {
            if (File.Exists(candidate))
            {
                return candidate;
            }
        }

        throw new FileNotFoundException(
            $"Could not locate {executableName}. Set {environmentVariable} or build/install Oxygen.Engine.");
    }

    private static IEnumerable<string> EnumerateCandidates(string executableName)
    {
        const string configuration =
#if DEBUG
            "Debug";
#else
            "Release";
#endif

        var installation = Oxygen.Managed.Core.Compatibility.EditorNativeInstallation.Discover(AppContext.BaseDirectory, configuration);
        yield return Path.Combine(installation.EngineRoot, "bin", executableName);

        var current = new DirectoryInfo(AppContext.BaseDirectory);
        while (current is not null)
        {
            var engineRoot = Path.Combine(current.FullName, "projects", "Oxygen.Engine");
            yield return Path.Combine(engineRoot, "out", "install", configuration, "bin", executableName);
            yield return Path.Combine(engineRoot, "out", "build-vs", "bin", configuration, executableName);
            yield return Path.Combine(engineRoot, "out", "build-ninja", "bin", configuration, executableName);

            current = current.Parent;
        }
    }
}
