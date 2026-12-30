// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Shell.Windows;
using Windows.Foundation;

namespace Oxygen.Editor.Shell.Unit.Tests.Windows;

/// <summary>A tool window opens where the last of its kind was, and a store that fails keeps none from opening or closing.</summary>
[TestClass]
public sealed class ToolWindowPlacementsTests
{
    private static readonly ToolWindowKind Kind = new("Brushes", "Brushes", new Size(200, 200), new Size(100, 100));
    private static readonly ToolWindowKind Other = new("Colors", "Colors", new Size(200, 200), new Size(100, 100));

    /// <summary>Each kind has a place of its own.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Save_IsLoadedForTheSameKindOnly()
    {
        var kept = new Dictionary<string, string>(StringComparer.Ordinal);
        var settings = new Mock<IEditorSettingsManager>();
        _ = settings.Setup(static value => value.SaveSettingAsync(It.IsAny<SettingKey<string>>(), It.IsAny<string>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .Callback((SettingKey<string> key, string place, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => kept[key.ToString()!] = place)
            .Returns(Task.CompletedTask);
        _ = settings.Setup(static value => value.LoadSettingAsync(It.IsAny<SettingKey<string>>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .Returns((SettingKey<string> key, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => Task.FromResult(kept.GetValueOrDefault(key.ToString()!)));
        var placements = new ToolWindowPlacements(settings.Object);

        await placements.SaveAsync(Kind, "over there").ConfigureAwait(false);

        _ = (await placements.LoadAsync(Kind).ConfigureAwait(false)).Should().Be("over there");
        _ = (await placements.LoadAsync(Other).ConfigureAwait(false)).Should().BeNull();
    }

    /// <summary>A store that fails means no place, and no failure.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task StoreFails_IsNoFailureOfTheWindow()
    {
        var settings = new Mock<IEditorSettingsManager>();
        _ = settings.Setup(static value => value.SaveSettingAsync(It.IsAny<SettingKey<string>>(), It.IsAny<string>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .ThrowsAsync(new IOException("the disk is full"));
        _ = settings.Setup(static value => value.LoadSettingAsync(It.IsAny<SettingKey<string>>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .ThrowsAsync(new IOException("the disk is gone"));
        var placements = new ToolWindowPlacements(settings.Object);

        await placements.SaveAsync(Kind, "over there").ConfigureAwait(false);

        _ = (await placements.LoadAsync(Kind).ConfigureAwait(false)).Should().BeNull();
    }
}
