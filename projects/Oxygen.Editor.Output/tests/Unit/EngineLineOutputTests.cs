// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Controls.OutputConsole.Model;
using Microsoft.Extensions.Logging;
using Moq;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Shell.Windows;
using Serilog.Events;

namespace Oxygen.Editor.Output.Unit.Tests;

/// <summary>A line and what the engine has said to it are entries of that engine, in the engine's words.</summary>
[TestClass]
public sealed class EngineLineOutputTests
{
    private readonly Mock<IEngineLineLog> log = new();
    private readonly Mock<IPlacementService> placement = new();
    private readonly OutputLogBuffer buffer = new(new SubsystemMap((KeyValuePair<string, string>[])[new(OutputModule.PlayerSource, "Player")]));

    /// <summary>The answer has the text of the engine, and the panel comes forward once, with the line.</summary>
    [TestMethod]
    public void Line_ShowsWithItsAnswer_AndBringsThePanelForward()
    {
        const string table = "pool     used\ntextures 512 MiB";
        using var output = new EngineLineOutput(this.log.Object, this.buffer, this.placement.Object);

        this.Raise(EngineTarget.Editor, LogLevel.Information, "gfx.memory.stats", isTyped: true);
        this.Raise(EngineTarget.Editor, LogLevel.Information, table, isTyped: false);

        _ = this.buffer.Select(static entry => entry.Message).Should().Equal("❯ gfx.memory.stats", table);
        _ = this.buffer.Select(static entry => entry.Source).Should().AllBe(EngineConsoles.EditorLogSource);
        this.placement.Verify(static value => value.ShowPanelAsync(OutputModule.PanelId, It.IsAny<WindowPlacement>()), Times.Once);
    }

    /// <summary>A failure is an error, and a line that was called off a warning.</summary>
    /// <param name="level">How the line ended.</param>
    /// <param name="expected">The level the panel shows.</param>
    [TestMethod]
    [DataRow(LogLevel.Error, LogEventLevel.Error)]
    [DataRow(LogLevel.Warning, LogEventLevel.Warning)]
    public void Answer_ShowsHowTheLineEnded(LogLevel level, LogEventLevel expected)
    {
        using var output = new EngineLineOutput(this.log.Object, this.buffer, this.placement.Object);

        this.Raise(EngineTarget.Editor, level, "the engine's words", isTyped: false);

        _ = this.buffer.Should().ContainSingle().Which.Level.Should().Be(expected);
    }

    /// <summary>A line for the game stands among the player's entries.</summary>
    [TestMethod]
    public void LineForTheGame_BelongsToThePlayer()
    {
        using var output = new EngineLineOutput(this.log.Object, this.buffer, this.placement.Object);

        this.Raise(EngineTarget.Game, LogLevel.Information, "ngin.pause", isTyped: true);

        _ = this.buffer.Should().ContainSingle().Which.Source.Should().Be(OutputModule.PlayerSource);
    }

    private void Raise(EngineTarget target, LogLevel level, string text, bool isTyped)
        => this.log.Raise(static value => value.LineLogged += null, new EngineLineLogEventArgs(target, level, text, isTyped));
}
