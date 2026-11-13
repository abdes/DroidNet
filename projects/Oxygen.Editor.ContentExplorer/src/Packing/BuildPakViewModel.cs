// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Aura.Dialogs;
using Oxygen.Editor.ContentPipeline.Packing;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>
/// The Build pak dialog: the pak's output and content version, the two choices of a build, and the library paks it
/// depends on, lowest first.
/// </summary>
public sealed partial class BuildPakViewModel : ObservableObject
{
    private static readonly IReadOnlyDictionary<string, IReadOnlyList<string>> PakFileTypes
        = new Dictionary<string, IReadOnlyList<string>>(StringComparer.Ordinal) { ["Oxygen pak"] = [".pak"] };

    private readonly IDialogService dialogs;

    /// <summary>Initializes a new instance of the <see cref="BuildPakViewModel"/> class.</summary>
    /// <param name="projectName">The project the pak is built from.</param>
    /// <param name="initial">The output and version the dialog starts from.</param>
    /// <param name="isFirstBuild">Whether the project has no earlier build.</param>
    /// <param name="dependencies">The dependency paks, lowest first.</param>
    /// <param name="dialogs">Shows the output picker.</param>
    public BuildPakViewModel(string projectName, PakBuildRequest initial, bool isFirstBuild, IReadOnlyList<PakDependency> dependencies, IDialogService dialogs)
    {
        ArgumentNullException.ThrowIfNull(initial);
        ArgumentNullException.ThrowIfNull(dependencies);
        this.dialogs = dialogs;
        this.Subtitle = $"{projectName} · cooks what changed, then packs its cooked root with PakTool";
        this.OutputPath = initial.OutputPath;
        this.ContentVersion = initial.ContentVersion.ToString(CultureInfo.InvariantCulture);
        this.VersionNote = isFirstBuild ? "The project's first build; kept in the project." : "One more than the last build; kept in the project.";
        this.Dependencies = [.. dependencies.Select(static dependency => new BuildPakDependency(dependency.Library, dependency.Pak.FullPath))];
    }

    /// <summary>Gets what the build does, for the project.</summary>
    public string Subtitle { get; }

    /// <summary>Gets what the content version starts from.</summary>
    public string VersionNote { get; }

    /// <summary>Gets the library paks the build depends on, lowest first.</summary>
    public IReadOnlyList<BuildPakDependency> Dependencies { get; }

    /// <summary>Gets or sets the absolute path of the pak.</summary>
    [ObservableProperty]
    public partial string OutputPath { get; set; }

    /// <summary>Gets or sets the content version, as typed.</summary>
    [ObservableProperty]
    public partial string ContentVersion { get; set; }

    /// <summary>Gets why the choices cannot build, or an empty string.</summary>
    [ObservableProperty]
    public partial string Error { get; private set; } = string.Empty;

    /// <summary>Gets the request the choices make, once <see cref="Validate"/> accepted them.</summary>
    public PakBuildRequest? Request { get; private set; }

    /// <summary>Checks the choices and makes the request.</summary>
    /// <returns>Whether the choices can build.</returns>
    public bool Validate()
    {
        this.Request = null;
        var output = this.OutputPath.Trim();
        if (output.Length == 0 || !Path.IsPathFullyQualified(output) || !string.Equals(Path.GetExtension(output), ".pak", StringComparison.OrdinalIgnoreCase))
        {
            this.Error = "Choose a full path for the pak, ending in .pak.";
            return false;
        }

        if (!ushort.TryParse(this.ContentVersion.Trim(), NumberStyles.None, CultureInfo.InvariantCulture, out var version))
        {
            this.Error = string.Create(CultureInfo.InvariantCulture, $"The content version is a whole number from 0 to {ushort.MaxValue}.");
            return false;
        }

        this.Error = string.Empty;
        this.Request = new PakBuildRequest(Path.GetFullPath(output), version);
        return true;
    }

    [RelayCommand]
    private async Task BrowseAsync()
    {
        var current = this.OutputPath.Trim();
        var folder = Path.IsPathFullyQualified(current) ? Path.GetDirectoryName(current) : null;
        var picked = await this.dialogs.PickSaveFileAsync(new FileSavePickerSpec("Pak output", "Oxygen.Editor.BuildPak", PakFileTypes)
        {
            SuggestedStartFolder = folder,
            SuggestedFileName = Path.GetFileName(current),
        }).ConfigureAwait(true);
        if (picked is not null)
        {
            this.OutputPath = picked;
        }
    }
}
