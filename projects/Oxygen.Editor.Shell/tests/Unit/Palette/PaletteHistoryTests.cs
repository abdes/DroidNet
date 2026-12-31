// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Shell.Palette;

namespace Oxygen.Editor.Shell.Unit.Tests.Palette;

/// <summary>The lines typed in the palette are there again the next time the editor starts.</summary>
[TestClass]
public sealed class PaletteHistoryTests
{
    /// <summary>A line typed before the kept ones have loaded comes after them, and all are kept.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Add_WhileLoading_KeepsTheEarlierLines()
    {
        var stored = new TaskCompletionSource<string[]?>(TaskCreationOptions.RunContinuationsAsynchronously);
        string[]? saved = null;
        var settings = new Mock<IEditorSettingsManager>();
        _ = settings.Setup(static value => value.LoadSettingAsync(PaletteHistory.Key, It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .Returns(stored.Task);
        _ = settings.Setup(static value => value.SaveSettingAsync(PaletteHistory.Key, It.IsAny<string[]>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
            .Callback((SettingKey<string[]> _, string[] lines, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => saved = lines)
            .Returns(Task.CompletedTask);
        var history = new PaletteHistory(new KeptStates(settings.Object));

        history.Add("typed now");
        stored.SetResult(["typed before"]);
        await history.FlushAsync().ConfigureAwait(false);

        _ = history.Lines.Should().Equal("typed before", "typed now");
        _ = saved.Should().Equal("typed before", "typed now");
    }

    /// <summary>Old lines make room for new ones.</summary>
    [TestMethod]
    public void Add_MoreThanAreKept_DropsTheOldest()
    {
        var history = new PaletteHistory(new KeptStates(Mock.Of<IEditorSettingsManager>()));

        for (var line = 0; line <= PaletteHistory.Capacity; line++)
        {
            history.Add(FormattableString.Invariant($"line {line}"));
        }

        _ = history.Lines.Should().HaveCount(PaletteHistory.Capacity).And.NotContain("line 0");
    }
}
