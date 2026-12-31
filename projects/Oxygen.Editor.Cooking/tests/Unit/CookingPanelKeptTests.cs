// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Moq;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.Projects;

namespace Oxygen.Editor.Cooking.Unit.Tests;

/// <summary>The Cooking panel is as the user left it.</summary>
[TestClass]
public sealed class CookingPanelKeptTests
{
    /// <summary>Show all and the width of the list are there at the next start; the list is never narrower than it can be.</summary>
    [TestMethod]
    public async Task NextStart_ShowsWhatTheUserLeft()
    {
        var settings = new InMemoryEditorSettings();
        var states = new KeptStates(settings);
        using (var panel = CreatePanel(states))
        {
            await panel.Loading.ConfigureAwait(false);
            panel.ShowAll = true;
            panel.RunListWidth = 310;
            await states.FlushAsync().ConfigureAwait(false);
        }

        using var next = CreatePanel(new KeptStates(settings));
        await next.Loading.ConfigureAwait(false);

        _ = next.ShowAll.Should().BeTrue();
        _ = next.RunListWidth.Should().Be(310);
        next.RunListWidth = 20;
        _ = next.RunListWidth.Should().Be(CookingPanelViewModel.MinRunListWidth);
    }

    // No cook runs here, so nothing needs the UI thread.
    private static CookingPanelViewModel CreatePanel(KeptStates states)
        => new(
            Mock.Of<ICookRunService>(static runs => runs.Runs == Array.Empty<CookRunSnapshot>()),
            Mock.Of<IContentPipelineService>(),
            Mock.Of<IProjectSession>(),
            Mock.Of<ICookRecovery>(),
            hosting: null!,
            states);
}
