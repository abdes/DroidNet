// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Data.Testing;

namespace Oxygen.Editor.Controls.Unit.UI.Tests.PropertyEditors;

/// <summary>The sections of the panels are open as the user left them.</summary>
[TestClass]
public sealed class OpenSectionsTests
{
    /// <summary>A section is as it was left; one that was never opened or closed is as its panel makes it.</summary>
    [TestMethod]
    public async Task IsOpen_AtTheNextStart_IsWhatTheUserLeft()
    {
        var settings = new InMemoryEditorSettings();
        var states = new KeptStates(settings);
        var sections = new OpenSections(states);
        sections.Keep("Material.Textures", isOpen: false);
        sections.Keep("Material.Advanced", isOpen: true);
        await states.FlushAsync().ConfigureAwait(false);

        var next = new OpenSections(new KeptStates(settings));

        _ = (await next.IsOpenAsync("Material.Textures").ConfigureAwait(false)).Should().BeFalse();
        _ = (await next.IsOpenAsync("Material.Advanced").ConfigureAwait(false)).Should().BeTrue();
        _ = (await next.IsOpenAsync("Material.Identity").ConfigureAwait(false)).Should().BeNull();
    }

    /// <summary>A section that is closed while the kept ones are read stays closed, and the others are not lost.</summary>
    [TestMethod]
    public async Task Keep_WhileTheSectionsLoad_IsNewerThanTheKeptOnes()
    {
        var load = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var settings = new InMemoryEditorSettings { BeforeLoad = () => load.Task };
        settings.Store(OpenSections.Key, SettingContext.Application(), new(StringComparer.Ordinal) { ["Scene.Fog"] = true, ["Scene.Play"] = false });
        var sections = new OpenSections(new KeptStates(settings));

        sections.Keep("Scene.Fog", isOpen: false);
        load.SetResult();

        _ = (await sections.IsOpenAsync("Scene.Fog").ConfigureAwait(false)).Should().BeFalse();
        _ = (await sections.IsOpenAsync("Scene.Play").ConfigureAwait(false)).Should().BeFalse();
    }
}
