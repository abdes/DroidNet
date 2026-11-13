// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Storage.Native;
using Oxygen.Editor.Projects.Mounts;
using Testably.Abstractions;

namespace Oxygen.Editor.Projects.Tests;

/// <summary>Verifies the project settings saved in the manifest.</summary>
public partial class ProjectManagerServiceTests
{
    /// <summary>A manifest written before settings existed reads with the default settings.</summary>
    [TestMethod]
    public void ManifestWithoutSettingsReadsTheDefaults()
    {
        var json = ProjectInfo.ToJson(new ProjectInfo("Settings", Category.Games)).Replace("\"Settings\"", "\"Unknown\"", StringComparison.Ordinal);

        var info = ProjectInfo.FromJson(json);

        _ = info.Settings.Should().Be(new ProjectSettings());
        _ = info.Settings.CookOnChange.Should().BeTrue();
    }

    /// <summary>The pak identity a build keeps reads back from the manifest as it was written.</summary>
    [TestMethod]
    public void ThePakIdentityRoundTripsThroughTheManifest()
    {
        var identity = new PakIdentity(Guid.CreateVersion7(), 7);
        var info = new ProjectInfo("Settings", Category.Games) { Settings = new ProjectSettings { Pak = identity } };

        var read = ProjectInfo.FromJson(ProjectInfo.ToJson(info));

        _ = read.Settings.Pak.Should().Be(identity);
        _ = ProjectInfo.FromJson(ProjectInfo.ToJson(new ProjectInfo("Settings", Category.Games))).Settings.Pak.Should().BeNull("a project keeps no identity before its first build");
    }

    /// <summary>Saving the settings changes only the settings and keeps an outside edit of the rest of the manifest.</summary>
    /// <returns>The asynchronous settings-save regression.</returns>
    [TestMethod]
    public async Task SettingsSaveKeepsTheRestOfTheManifest()
    {
        using var workspace = new AtomicWorkspace();
        var service = new ProjectManagerService(new NativeStorageProvider(new RealFileSystem()));
        var original = new ProjectInfo("Settings", Category.Games, workspace.Root) { Mounts = [new("Content", MountKind.Source, "Content")] };
        _ = (await service.SaveProjectInfoAsync(original).ConfigureAwait(false)).Should().BeTrue();
        var path = Path.Combine(workspace.Root, Constants.ProjectFileName);
        var external = new ProjectInfo(original.Id, "Externally edited", original.Category, original.Location) { Mounts = [.. original.Mounts] };
        await File.WriteAllTextAsync(path, ProjectInfo.ToJson(external), this.CancellationToken).ConfigureAwait(false);

        await service.SaveProjectSettingsAsync(workspace.Root, new ProjectSettings { CookOnChange = false }, this.CancellationToken).ConfigureAwait(false);

        var saved = ProjectInfo.FromJson(await File.ReadAllTextAsync(path, this.CancellationToken).ConfigureAwait(false));
        _ = saved.Settings.CookOnChange.Should().BeFalse();
        _ = saved.Name.Should().Be("Externally edited");
        _ = saved.Mounts.Should().Equal(original.Mounts);
    }
}
