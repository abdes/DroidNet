// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Specialized;
using System.Text.Json.Nodes;
using AwesomeAssertions;
using Microsoft.Extensions.Time.Testing;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.Runtime.Testing;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>A line goes to the engine as it was typed, and its answer comes back in the engine's words.</summary>
[TestClass]
public sealed class EngineConsoleTests
{
    /// <summary>The console does not take a line apart: it goes out once, as it was typed.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_SeveralCommands_SendsTheLineOnce()
    {
        using var fixture = new Fixture();
        fixture.Engine.OnLine = static (_, _) => Task.FromResult(FakeEngineCommands.Failed(-32601, "unknown command: foobar"));

        await fixture.Console.RunLineAsync("vtx.occlusion.enable false; foobar").ConfigureAwait(false);

        _ = fixture.Engine.Requests.Where(static request => string.Equals(request.Name, "cmd.run", StringComparison.Ordinal))
            .Should().ContainSingle().Which.Arguments["line"]!.GetValue<string>().Should().Be("vtx.occlusion.enable false; foobar");
        _ = fixture.Sent.Should().Equal("vtx.occlusion.enable false; foobar");
        _ = fixture.Ended.Should().ContainSingle().Which.Should().Equal(new EngineReply("unknown command: foobar", EngineReplyKind.Failed));
    }

    /// <summary>What the commands before a failure have said comes before the error.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_SecondCommandFails_TellsTheFirstAnswerAndTheError()
    {
        using var fixture = new Fixture();
        fixture.Engine.OnLine = static (_, _) => Task.FromResult(FakeEngineCommands.Failed(-32000, "it failed", "the first has worked"));

        await fixture.Console.RunLineAsync("one; two; three").ConfigureAwait(false);

        _ = fixture.Ended.Should().ContainSingle().Which.Should().Equal(
            new EngineReply("the first has worked", EngineReplyKind.Done),
            new EngineReply("it failed", EngineReplyKind.Failed));
    }

    /// <summary>A command that has worked and says nothing is told to have worked: silence would look like a failure.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_CommandSaysNothing_TellsItsStatus()
    {
        using var fixture = new Fixture();
        fixture.Engine.OnLine = static (_, _) => Task.FromResult(FakeEngineCommands.Ran("ngin.pause"));

        await fixture.Console.RunLineAsync("ngin.pause").ConfigureAwait(false);

        _ = fixture.Ended.Should().ContainSingle().Which.Should().Equal(new EngineReply("ngin.pause: Ok", EngineReplyKind.Done));
    }

    /// <summary>What an answer holds beside its text comes with it.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_AnswerHasData_KeepsIt()
    {
        using var fixture = new Fixture();
        fixture.Engine.OnLine = static (_, _) => Task.FromResult(FakeEngineCommands.Ran("cntt.dump_stats", "entries=3", new JsonObject { ["cache"] = 3 }));

        await fixture.Console.RunLineAsync("cntt.dump_stats cache").ConfigureAwait(false);

        var reply = fixture.Ended.Should().ContainSingle().Which.Should().ContainSingle().Subject;
        _ = reply.Text.Should().Be("entries=3");
        _ = JsonNode.Parse(reply.Data)!["cache"]!.GetValue<int>().Should().Be(3);
    }

    /// <summary>A line that takes long is among the running ones after a while, and can be called off there.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_TakesLong_RunsUntilItIsCalledOff()
    {
        using var fixture = new Fixture();
        fixture.Engine.OnLine = static async (_, token) =>
        {
            var stopped = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            await using var registration = token.Register(stopped.SetResult).ConfigureAwait(false);
            await stopped.Task.ConfigureAwait(false);
            return FakeEngineCommands.Failed(EngineError.CalledOffCode, "cancelled");
        };

        var running = fixture.Console.RunLineAsync("ngin.step 600");
        _ = fixture.Console.Running.Should().BeEmpty("a ring that blinks at every line helps nobody");
        await fixture.AdvanceUntilRunningAsync().ConfigureAwait(false);
        var line = fixture.Console.Running.Should().ContainSingle().Subject;
        line.CallOff();
        await running.ConfigureAwait(false);

        _ = line.Line.Should().Be("ngin.step 600");
        _ = fixture.Console.Running.Should().BeEmpty();
        _ = fixture.Ended.Should().ContainSingle().Which.Should().Equal(new EngineReply("cancelled", EngineReplyKind.CalledOff));
    }

    /// <summary>An engine that ends while a line runs ends the line too.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_EngineEnds_EndsTheLine()
    {
        using var fixture = new Fixture();
        var answer = new TaskCompletionSource<EngineAnswer>(TaskCreationOptions.RunContinuationsAsynchronously);
        fixture.Engine.OnLine = (_, _) => answer.Task;

        var running = fixture.Console.RunLineAsync("ngin.step 600");
        fixture.Engine.End();
        answer.SetException(new EngineCommandException(EngineCommandException.ConnectionClosedCode, "it is gone", data: null));
        await running.ConfigureAwait(false);

        _ = fixture.Ended.Should().ContainSingle().Which.Should().Equal(new EngineReply("it is gone", EngineReplyKind.Failed));
        _ = fixture.Console.Running.Should().BeEmpty();
    }

    /// <summary>Without an engine, a line has an answer that says so.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task RunLineAsync_NoEngine_IsAnswered()
    {
        using var fixture = new Fixture();
        fixture.Engine.End();

        await fixture.Console.RunLineAsync("gfx.vsync false").ConfigureAwait(false);

        _ = fixture.Console.IsAvailable.Should().BeFalse();
        _ = fixture.Ended.Should().ContainSingle().Which.Should().ContainSingle().Which.Kind.Should().Be(EngineReplyKind.Failed);
    }

    /// <summary>A variable that somebody else sets is read once, and has its new value.</summary>
    [TestMethod]
    public void Catalog_VariableSetFromElsewhere_IsReadOnce()
    {
        using var fixture = new Fixture();
        var asked = fixture.Engine.Requests.Count;

        fixture.Engine.SetFromElsewhere("gfx.vsync", JsonValue.Create(value: false));

        var request = fixture.Engine.Requests.Skip(asked).Should().ContainSingle().Subject;
        _ = request.Name.Should().Be("cvar.get");
        _ = request.Arguments["name"]!.GetValue<string>().Should().Be("gfx.vsync");
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].Value.Should().Be("false");
    }

    /// <summary>A variable that was set has the value that the engine gave it, which may be another one.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task SetAsync_ValueBeyondTheLimits_KnowsWhatTheEngineTook()
    {
        using var fixture = new Fixture();
        fixture.Engine.AddVariable("ngin.target_fps", "How many frames", JsonValue.Create(0), JsonValue.Create(0));
        fixture.Engine.Limit("ngin.target_fps", 0, 1000);

        var error = await fixture.Console.SetAsync("ngin.target_fps", "5000").ConfigureAwait(false);

        _ = error.Should().BeNull();
        _ = fixture.Console.Catalog.Variables["ngin.target_fps"].Value.Should().Be("1000");
    }

    /// <summary>A value that is not accepted has the engine's own words, and one that nobody could be asked for says so.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task SetAsync_NotTaken_TellsTheError()
    {
        using var fixture = new Fixture();

        _ = (await fixture.Console.SetAsync("gfx.vsync", "perhaps").ConfigureAwait(false)).Should().Be("value parse failed");
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].Value.Should().Be("true");

        fixture.Engine.End();
        _ = (await fixture.Console.SetAsync("gfx.vsync", "false").ConfigureAwait(false)).Should().NotBeNullOrEmpty();
    }

    /// <summary>A variable is changed when somebody has set it to another value than its default.</summary>
    [TestMethod]
    public void Variable_IsChanged_WhenSomebodyHasSetIt()
    {
        using var fixture = new Fixture();
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].IsChanged.Should().BeFalse();

        fixture.Engine.SetFromElsewhere("gfx.vsync", JsonValue.Create(value: false));
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].IsChanged.Should().BeTrue();

        fixture.Engine.SetFromElsewhere("gfx.vsync", JsonValue.Create(value: true));
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].IsChanged.Should().BeFalse("it has its default again");

        fixture.Engine.End();
        fixture.Engine.StartWith("gfx.vsync", JsonValue.Create(value: false));
        fixture.Engine.Start();
        _ = fixture.Console.Catalog.Variables["gfx.vsync"].IsChanged.Should().BeFalse("its program starts with this value");
    }

    /// <summary>Nothing stays of an engine that has ended, and the next one is asked again.</summary>
    [TestMethod]
    public void Catalog_EngineEndsAndStarts_IsReadAgain()
    {
        using var fixture = new Fixture();

        fixture.Engine.End();
        _ = fixture.Console.Catalog.Variables.Should().BeEmpty();
        _ = fixture.Console.Catalog.Commands.Should().BeEmpty();

        fixture.Engine.Start();
        _ = fixture.Console.Catalog.Variables.Should().ContainKey("gfx.vsync");
    }

    private sealed class Fixture : IDisposable
    {
        private readonly FakeTimeProvider time = new();

        public Fixture()
        {
            this.Engine.AddVariable("gfx.vsync", "Wait for the display", JsonValue.Create(value: true), JsonValue.Create(value: true));
            this.Engine.Start();
            this.Console = new EngineConsole(this.Engine, this.time);
            this.Console.LineSent += (_, args) => this.Sent.Add(args.Line);
            this.Console.LineEnded += (_, args) => this.Ended.Add(args.Replies);
        }

        public FakeEngineCommands Engine { get; } = new();

        public EngineConsole Console { get; }

        public List<string> Sent { get; } = [];

        public List<IReadOnlyList<EngineReply>> Ended { get; } = [];

        // The console adds the line on another thread, once its clock has moved.
        public async Task AdvanceUntilRunningAsync()
        {
            var shown = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            ((INotifyCollectionChanged)this.Console.Running).CollectionChanged += (_, _) => shown.TrySetResult();
            this.time.Advance(EngineConsole.RunningAfter);
            await shown.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }

        public void Dispose() => this.Console.Dispose();
    }
}
