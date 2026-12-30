// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Specialized;
using System.Text.Json.Nodes;
using AwesomeAssertions;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.Runtime.Testing;

namespace Oxygen.Editor.LivePreview.Tests.Consoles;

/// <summary>A line goes to the game while one runs, and to the editor's engine otherwise.</summary>
[TestClass]
public sealed class EngineConsolesTests
{
    /// <summary>A game that starts takes the lines, and the editor's engine has them again when it ends.</summary>
    [TestMethod]
    public void Target_FollowsTheGame()
    {
        using var fixture = new Fixture();
        _ = fixture.Consoles.Target.Should().Be(EngineTarget.Editor);
        _ = fixture.Consoles.HasGame.Should().BeFalse("without a game there is nothing to choose");

        fixture.Game.Start();
        _ = fixture.Consoles.Target.Should().Be(EngineTarget.Game);
        _ = fixture.Consoles.HasGame.Should().BeTrue();

        fixture.Game.End();
        _ = fixture.Consoles.Target.Should().Be(EngineTarget.Editor);
        _ = fixture.Consoles.HasGame.Should().BeFalse();
    }

    /// <summary>A game that starts while a line is typed does not take it; the target turns when the palette goes.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task HoldTarget_WhileAGameStarts_KeepsTheLineForTheEditor()
    {
        using var fixture = new Fixture();
        var hold = fixture.Consoles.HoldTarget();

        fixture.Game.Start();
        await fixture.Consoles.Current.RunLineAsync("gfx.vsync false").ConfigureAwait(false);
        hold.Dispose();

        _ = LinesOf(fixture.Editor).Should().Equal("gfx.vsync false");
        _ = LinesOf(fixture.Game).Should().BeEmpty();
        _ = fixture.Consoles.Target.Should().Be(EngineTarget.Game);
    }

    /// <summary>The line is logged for its engine, then each answer, with how it ended.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task LineLogged_TellsTheLineThenItsAnswers()
    {
        using var fixture = new Fixture();
        fixture.Editor.OnLine = static (_, _) => Task.FromResult(FakeEngineCommands.Failed(-32000, "the second has failed", "the first has worked"));

        await fixture.Consoles.Current.RunLineAsync("one; two").ConfigureAwait(false);

        _ = fixture.Logged.Select(static entry => (entry.Target, entry.IsTyped, entry.Level, entry.Text)).Should().Equal(
            (EngineTarget.Editor, true, LogLevel.Information, "one; two"),
            (EngineTarget.Editor, false, LogLevel.Information, "the first has worked"),
            (EngineTarget.Editor, false, LogLevel.Error, "the second has failed"));
    }

    /// <summary>A line that runs in the game when it ends has its end there, and goes to no other engine.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task GameEnds_LineOfTheGameEndsAndIsNotSentAgain()
    {
        using var fixture = new Fixture();
        var answer = new TaskCompletionSource<EngineAnswer>(TaskCreationOptions.RunContinuationsAsynchronously);
        fixture.Game.Start();
        fixture.Game.OnLine = (_, _) => answer.Task;

        var ending = fixture.Consoles.Current.RunLineAsync("ngin.step 600");
        await fixture.AdvanceUntilRunningAsync().ConfigureAwait(false);
        _ = fixture.Consoles.Running.Should().ContainSingle().Which.Target.Should().Be(EngineTarget.Game);
        fixture.Game.End();
        answer.SetException(new EngineCommandException(EngineCommandException.ConnectionClosedCode, "it is gone", data: null));
        await ending.ConfigureAwait(false);

        _ = fixture.Consoles.Running.Should().BeEmpty();
        _ = fixture.Logged[^1].Target.Should().Be(EngineTarget.Game);
        _ = fixture.Logged[^1].Level.Should().Be(LogLevel.Error);
        _ = LinesOf(fixture.Editor).Should().BeEmpty();
    }

    /// <summary>What is a setting of the viewports is no change there. In a game, it is a variable like any other.</summary>
    [TestMethod]
    public void ChangedIn_LeavesOutTheSettingsOfTheViewports()
    {
        using var fixture = new Fixture();
        foreach (var engine in new[] { fixture.Editor, fixture.Game })
        {
            engine.AddVariable("gfx.vsync", "Wait for the display", JsonValue.Create(value: false), JsonValue.Create(value: true));
            engine.AddVariable("vtx.fog.enable", "Draw the fog", JsonValue.Create(value: false), JsonValue.Create(value: true));
        }

        fixture.Editor.End();
        fixture.Editor.Start();
        fixture.Game.Start();

        _ = fixture.Consoles.ChangedIn(EngineTarget.Editor).Select(static variable => variable.Name).Should().Equal("vtx.fog.enable");
        _ = fixture.Consoles.ChangedIn(EngineTarget.Game).Select(static variable => variable.Name).Should().Equal("gfx.vsync", "vtx.fog.enable");
    }

    private static IEnumerable<string> LinesOf(FakeEngineCommands engine)
        => engine.Requests.Where(static request => string.Equals(request.Name, "cmd.run", StringComparison.Ordinal)).Select(static request => request.Arguments["line"]!.GetValue<string>());

    private sealed class Fixture : IDisposable
    {
        private readonly FakeTimeProvider time = new();

        public Fixture()
        {
            this.Editor.Start();
            this.Consoles = new EngineConsoles(this.Editor, this.Game, this.time);
            this.Consoles.LineLogged += (_, args) => this.Logged.Add(args);
        }

        public FakeEngineCommands Editor { get; } = new();

        public FakeEngineCommands Game { get; } = new();

        public EngineConsoles Consoles { get; }

        public List<EngineLineLogEventArgs> Logged { get; } = [];

        // The line is added on another thread, once the clock has moved.
        public async Task AdvanceUntilRunningAsync()
        {
            var shown = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            ((INotifyCollectionChanged)this.Consoles.Running).CollectionChanged += (_, _) => shown.TrySetResult();
            this.time.Advance(EngineConsole.RunningAfter);
            await shown.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }

        public void Dispose() => this.Consoles.Dispose();
    }
}
