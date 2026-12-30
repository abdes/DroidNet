// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.Testing;

namespace Oxygen.Editor.Viewports.Unit.Tests;

/// <summary>The viewport says how many variables somebody has changed in its engine, for as long as it is true.</summary>
[TestClass]
public sealed class EngineVariablesAccessTests
{
    /// <summary>Two kept values are told when the engine is ready, and nothing after both were reset, or in a game.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Note_CountsWhatIsChangedInTheEditorsEngine()
    {
        var editor = new FakeEngineCommands();
        var game = new FakeEngineCommands();
        editor.AddVariable("vtx.fog.enable", "Draw the fog", JsonValue.Create(value: false), JsonValue.Create(value: true));
        editor.AddVariable("vtx.fog.distance", "Where it begins", JsonValue.Create(5), JsonValue.Create(20));
        game.AddVariable("phys.gravity", "How things fall", JsonValue.Create(1), JsonValue.Create(9));
        using var consoles = new EngineConsoles(editor, game, TimeProvider.System);
        using var access = new EngineVariablesAccess(consoles, static _ => Task.CompletedTask);
        _ = access.HasNote.Should().BeFalse("no engine has told anything");

        editor.Start();
        _ = access.Note.Should().Be("2 engine variables changed");

        _ = await consoles.Editor.SetAsync("vtx.fog.enable", "true").ConfigureAwait(false);
        _ = access.Note.Should().Be("1 engine variable changed");

        _ = await consoles.Editor.SetAsync("vtx.fog.distance", "20").ConfigureAwait(false);
        game.Start();
        _ = access.HasNote.Should().BeFalse();
    }

    /// <summary>The note leads to the changed variables, and the settings to all of them.</summary>
    [TestMethod]
    public void Commands_AskForTheChangedOnesOrForAll()
    {
        var asked = new List<bool>();
        using var consoles = new EngineConsoles(new FakeEngineCommands(), new FakeEngineCommands(), TimeProvider.System);
        using var access = new EngineVariablesAccess(
            consoles,
            onlyChanged =>
            {
                asked.Add(onlyChanged);
                return Task.CompletedTask;
            });

        access.ShowChangedCommand.Execute(parameter: null);
        access.ShowCommand.Execute(parameter: null);

        _ = asked.Should().Equal(true, false);
    }
}
