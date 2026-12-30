// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>
/// Checks the JSON-RPC client against an in-process server that speaks the control protocol: one JSON object per
/// line over loopback TCP.
/// </summary>
[TestClass]
public sealed class RemoteControlClientTests
{
    private const string Token = "secret";

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public async Task ConnectAsync_IntroducesTheClientAsOwner()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var connecting = RemoteControlClient.ConnectAsync(new RemoteControlEndpoint(server.Port, Token), "Editor", owner: true, logger: null, this.TestContext.CancellationToken);

        var hello = await server.ReadAsync().ConfigureAwait(false);
        await server.ReplyAsync(hello, new JsonObject { ["owner"] = true }).ConfigureAwait(false);
        var client = await connecting.ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);

        _ = hello["method"]!.GetValue<string>().Should().Be("rpc.hello");
        _ = hello["params"]!["token"]!.GetValue<string>().Should().Be(Token);
        _ = hello["params"]!["owner"]!.GetValue<bool>().Should().BeTrue();
        _ = hello["params"]!["json"]!.GetValue<bool>().Should().BeTrue("the editor reads the values of an answer, and not its text");
        _ = client.IsClosed.Should().BeFalse();
    }

    [TestMethod]
    public async Task ConnectAsync_FailsWhenOwnershipIsRefused()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var connecting = RemoteControlClient.ConnectAsync(new RemoteControlEndpoint(server.Port, Token), "Editor", owner: true, logger: null, this.TestContext.CancellationToken);

        await server.ReplyAsync(await server.ReadAsync().ConfigureAwait(false), new JsonObject { ["owner"] = false }).ConfigureAwait(false);

        var connect = async () => await connecting.ConfigureAwait(false);
        _ = await connect.Should().ThrowAsync<RemoteControlException>().ConfigureAwait(false);
    }

    [TestMethod]
    public async Task RequestAsync_CompletesWithItsOwnReplyWhenRepliesArriveOutOfOrder()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);

        var first = client.RequestAsync("ngin.session.begin", new JsonObject { ["scene"] = "/Content/Scenes/A.oscene" }, this.TestContext.CancellationToken);
        var second = client.RequestAsync("ngin.pause", parameters: null, this.TestContext.CancellationToken);
        var firstRequest = await server.ReadAsync().ConfigureAwait(false);
        var secondRequest = await server.ReadAsync().ConfigureAwait(false);
        await server.ReplyAsync(secondRequest, new JsonObject { ["output"] = "paused" }).ConfigureAwait(false);
        await server.ReplyAsync(firstRequest, new JsonObject { ["output"] = "loaded" }).ConfigureAwait(false);

        _ = (await second.ConfigureAwait(false))!["output"]!.GetValue<string>().Should().Be("paused");
        _ = (await first.ConfigureAwait(false))!["output"]!.GetValue<string>().Should().Be("loaded");
        _ = firstRequest["params"]!["scene"]!.GetValue<string>().Should().Be("/Content/Scenes/A.oscene");
    }

    [TestMethod]
    public async Task RequestAsync_ThrowsTheCommandFailureWithItsData()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);

        var request = client.RequestAsync("ngin.session.begin", parameters: null, this.TestContext.CancellationToken);
        var sent = await server.ReadAsync().ConfigureAwait(false);
        await server.SendAsync(new JsonObject
        {
            ["jsonrpc"] = "2.0",
            ["id"] = sent["id"]!.DeepClone(),
            ["error"] = new JsonObject { ["code"] = -32000, ["message"] = "the scene failed", ["data"] = new JsonObject { ["output"] = "no camera" } },
        }).ConfigureAwait(false);

        var run = async () => await request.ConfigureAwait(false);
        var failure = (await run.Should().ThrowAsync<EngineCommandException>().ConfigureAwait(false)).Which;
        _ = failure.Code.Should().Be(-32000);
        _ = failure.Message.Should().Be("the scene failed");
        _ = failure.ErrorData!["output"]!.GetValue<string>().Should().Be("no camera");
    }

    [TestMethod]
    public async Task NotifyAsync_SendsNoIdAndExpectsNoReply()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);

        await client.NotifyAsync("ngin.quit", parameters: null, this.TestContext.CancellationToken).ConfigureAwait(false);

        var sent = await server.ReadAsync().ConfigureAwait(false);
        _ = sent["method"]!.GetValue<string>().Should().Be("ngin.quit");
        _ = sent.ContainsKey("id").Should().BeFalse();
    }

    [TestMethod]
    public async Task Events_ArriveInOrderAndHeldEventsCanBeReadBack()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);
        var received = new List<RemoteEvent>();
        var two = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        client.EventReceived += (_, args) =>
        {
            received.Add(args.Event);
            if (received.Count == 2)
            {
                two.SetResult();
            }
        };

        await server.SendEventAsync(7, RemoteEvent.LifecycleTopic, new JsonObject { ["state"] = "session_started", ["scene"] = "/S.oscene" }).ConfigureAwait(false);
        await server.SendEventAsync(8, RemoteEvent.LogTopic, new JsonObject { ["severity"] = "info", ["channel"] = "script", ["text"] = "hello" }).ConfigureAwait(false);
        await two.Task.WaitAsync(this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = received.Select(static value => (value.Sequence, value.Topic)).Should().Equal((7L, RemoteEvent.LifecycleTopic), (8L, RemoteEvent.LogTopic));
        _ = received[0].GetString("state").Should().Be("session_started");
        _ = received[1].GetString("missing").Should().BeEmpty();

        var reading = client.ReadEventsAsync(since: 0, (string[])[RemoteEvent.LifecycleTopic], this.TestContext.CancellationToken);
        var request = await server.ReadAsync().ConfigureAwait(false);
        await server.ReplyAsync(request, new JsonObject
        {
            ["events"] = new JsonArray(new JsonObject { ["seq"] = 3, ["frame"] = 1, ["topic"] = RemoteEvent.LifecycleTopic, ["data"] = new JsonObject { ["state"] = "scene_loaded" } }),
            ["next_seq"] = 9,
            ["dropped"] = 0,
        }).ConfigureAwait(false);

        var held = await reading.ConfigureAwait(false);
        _ = request["method"]!.GetValue<string>().Should().Be("rpc.events");
        _ = held.Should().ContainSingle().Which.GetString("state").Should().Be("scene_loaded");
    }

    [TestMethod]
    public async Task ServerClosing_FailsPendingRequestsAndRaisesDisconnectedOnce()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);
        var disconnects = 0;
        var disconnected = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        client.Disconnected += (_, _) =>
        {
            _ = Interlocked.Increment(ref disconnects);
            disconnected.TrySetResult();
        };
        var pending = client.RequestAsync("ngin.session.end", parameters: null, this.TestContext.CancellationToken);
        _ = await server.ReadAsync().ConfigureAwait(false);

        await server.DisposeAsync().ConfigureAwait(false);
        await disconnected.Task.WaitAsync(this.TestContext.CancellationToken).ConfigureAwait(false);

        var wait = async () => await pending.ConfigureAwait(false);
        _ = (await wait.Should().ThrowAsync<EngineCommandException>().ConfigureAwait(false)).Which.Code
            .Should().Be(EngineCommandException.ConnectionClosedCode);
        _ = client.IsClosed.Should().BeTrue();
        _ = disconnects.Should().Be(1);
    }

    [TestMethod]
    public async Task RunAsync_GivesTheAnswerOfACommandThatFailed()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);

        var running = client.RunAsync("cmd.run", new JsonObject { ["line"] = "foobar" }, this.TestContext.CancellationToken);
        await server.FailAsync(await server.ReadAsync().ConfigureAwait(false), -32601, "unknown command: foobar").ConfigureAwait(false);

        var answer = await running.ConfigureAwait(false);
        _ = answer.Error!.Code.Should().Be(-32601);
        _ = answer.Error.Message.Should().Be("unknown command: foobar", "the engine's words are given as they are");
    }

    [TestMethod]
    public async Task RunAsync_CalledOff_TellsTheServerAndGivesItsAnswer()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);
        using var callOff = new CancellationTokenSource();

        var running = client.RunAsync("ngin.step", new JsonObject { ["frames"] = 600 }, callOff.Token);
        var sent = await server.ReadAsync().ConfigureAwait(false);
        await callOff.CancelAsync().ConfigureAwait(false);
        var cancel = await server.ReadAsync().ConfigureAwait(false);
        _ = running.IsCompleted.Should().BeFalse("the server has not answered yet");
        await server.FailAsync(sent, EngineError.CalledOffCode, "cancelled").ConfigureAwait(false);

        _ = cancel["method"]!.GetValue<string>().Should().Be("rpc.cancel");
        _ = cancel["params"]!["id"]!.GetValue<long>().Should().Be(sent["id"]!.GetValue<long>());
        _ = (await running.ConfigureAwait(false)).Error!.Code.Should().Be(EngineError.CalledOffCode);
    }

    [TestMethod]
    public async Task RequestAsync_Cancelled_CallsTheCommandOffAndStopsWaiting()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var client = await this.ConnectAsync(server).ConfigureAwait(false);
        await using var clientLifetime = client.ConfigureAwait(false);
        using var callOff = new CancellationTokenSource();

        var request = client.RequestAsync("ngin.session.begin", parameters: null, callOff.Token);
        _ = await server.ReadAsync().ConfigureAwait(false);
        await callOff.CancelAsync().ConfigureAwait(false);

        var wait = async () => await request.ConfigureAwait(false);
        _ = await wait.Should().ThrowAsync<OperationCanceledException>().ConfigureAwait(false);
        _ = (await server.ReadAsync().ConfigureAwait(false))["method"]!.GetValue<string>().Should().Be("rpc.cancel");
    }

    private async Task<RemoteControlClient> ConnectAsync(FakeControlServer server)
    {
        var connecting = RemoteControlClient.ConnectAsync(new RemoteControlEndpoint(server.Port, Token), "Editor", owner: false, logger: null, this.TestContext.CancellationToken);
        await server.ReplyAsync(await server.ReadAsync().ConfigureAwait(false), new JsonObject { ["owner"] = false }).ConfigureAwait(false);
        return await connecting.ConfigureAwait(false);
    }
}
