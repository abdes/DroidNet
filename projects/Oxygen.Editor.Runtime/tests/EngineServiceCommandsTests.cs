// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using DroidNet.Hosting.WinUI;
using Moq;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>The editor's engine takes commands while it runs, and every viewport is drawn again after each.</summary>
[TestClass]
public sealed class EngineServiceCommandsTests
{
    private static readonly TimeSpan Limit = TimeSpan.FromSeconds(5);

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public async Task RunningEngine_TakesCommandsUntilItIsShutDown()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var native = new FakeEngineSession { Connect = token => ConnectAsync(server, token) };
        var service = Create(native);
        await using var lifetime = service.ConfigureAwait(false);

        await this.StartAsync(service, server).ConfigureAwait(false);
        var running = service.Commands.RunAsync("cvar.get", new JsonObject { ["name"] = "gfx.vsync" }, this.TestContext.CancellationToken);
        await server.ReplyAsync(await server.ReadAsync().ConfigureAwait(false), new JsonObject { ["data"] = new JsonObject { ["value"] = true } }).ConfigureAwait(false);

        _ = (await running.ConfigureAwait(false)).Data!["value"]!.GetValue<bool>().Should().BeTrue();
        await service.ShutdownAsync().ConfigureAwait(false);
        _ = service.Commands.IsAvailable.Should().BeFalse();
        var late = async () => await service.Commands.RunAsync("cmd.list", arguments: null, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = (await late.Should().ThrowAsync<EngineCommandException>().ConfigureAwait(false)).Which.Code.Should().Be(EngineCommandException.ConnectionClosedCode);
    }

    [TestMethod]
    public async Task CommandThatHasRun_DrawsEveryPaneAndIsTold()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var native = new FakeEngineSession { Connect = token => ConnectAsync(server, token) };
        var service = Create(native);
        await using var lifetime = service.ConfigureAwait(false);
        await this.StartAsync(service, server).ConfigureAwait(false);
        var told = new TaskCompletionSource<CommandRanEventArgs>(TaskCreationOptions.RunContinuationsAsynchronously);
        service.Commands.CommandRan += (_, args) => told.TrySetResult(args);

        var command = new JsonObject { ["command"] = "cvar.set", ["args"] = new JsonObject { ["name"] = "gfx.vsync", ["value"] = false } };
        await server.SendEventAsync(1, RemoteEvent.CommandTopic, new JsonObject { ["commands"] = new JsonArray(command) }).ConfigureAwait(false);

        var ran = (await told.Task.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(false)).Commands.Should().ContainSingle().Subject;
        _ = ran.Name.Should().Be("cvar.set");
        _ = ran.Arguments["name"]!.GetValue<string>().Should().Be("gfx.vsync");
        _ = native.PaneRenders.Should().Be(1);
    }

    [TestMethod]
    public async Task Quit_ShutsTheEngineDownAndNeverReachesIt()
    {
        var server = await FakeControlServer.StartAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await using var serverLifetime = server.ConfigureAwait(false);
        var native = new FakeEngineSession { Connect = token => ConnectAsync(server, token) };
        var service = Create(native);
        await using var lifetime = service.ConfigureAwait(false);
        await this.StartAsync(service, server).ConfigureAwait(false);
        var states = new List<EngineServiceState>();
        service.StateChanged += (_, args) => states.Add(args.State);

        var running = service.Commands.RunAsync("cmd.run", new JsonObject { ["line"] = "gfx.vsync false; ngin.quit" }, this.TestContext.CancellationToken);
        var sent = await server.ReadAsync().ConfigureAwait(false);
        var ran = new JsonObject { ["command"] = "cvar.set", ["status"] = "Ok", ["output"] = "gfx.vsync = false" };
        await server.ReplyAsync(sent, new JsonObject { ["data"] = new JsonObject { ["commands"] = new JsonArray(ran) } }).ConfigureAwait(false);
        var answer = await running.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = sent["params"]!["line"]!.GetValue<string>().Should().Be("gfx.vsync false", "the editor keeps the quit for itself");
        _ = states.Should().Equal((EngineServiceState[])[EngineServiceState.ShuttingDown, EngineServiceState.NoEngine], "it is the editor's own shutdown, and no engine that ended by itself");
        _ = answer.Data!["commands"]!.AsArray().Select(static command => command!["command"]!.GetValue<string>()).Should().Equal("cvar.set", "ngin.quit");
    }

    [TestMethod]
    public async Task EngineThatCannotBeReached_RunsWithoutCommands()
    {
        var service = Create(new FakeEngineSession());
        await using var lifetime = service.ConfigureAwait(false);

        _ = await service.InitializeAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await service.StartAsync().ConfigureAwait(false);

        _ = service.State.Should().Be(EngineServiceState.Running);
        _ = service.Commands.IsAvailable.Should().BeFalse();
    }

    private static Task<RemoteControlClient> ConnectAsync(FakeControlServer server, CancellationToken cancellationToken)
        => RemoteControlClient.ConnectAsync(new RemoteControlEndpoint(server.Port, "secret"), "Editor", owner: false, logger: null, cancellationToken);

    private static EngineService Create(FakeEngineSession native)
        => new(new HostingContext { Dispatcher = null!, Application = null!, DispatcherScheduler = null! }, () => native, Mock.Of<IOperationResultPublisher>());

    // Starts the engine, and answers the hello and the subscription of its connection.
    private async Task StartAsync(EngineService service, FakeControlServer server)
    {
        var available = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        service.Commands.AvailabilityChanged += (_, _) => available.TrySetResult();
        _ = await service.InitializeAsync(this.TestContext.CancellationToken).ConfigureAwait(false);
        await service.StartAsync().ConfigureAwait(false);
        await server.ReplyAsync(await server.ReadAsync().ConfigureAwait(false), []).ConfigureAwait(false);
        var subscription = await server.ReadAsync().ConfigureAwait(false);
        _ = subscription["params"]!["topics"]!.AsArray().Should().ContainSingle().Which!.GetValue<string>().Should().Be(RemoteEvent.CommandTopic);
        await server.ReplyAsync(subscription, []).ConfigureAwait(false);
        await available.Task.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = service.Commands.IsAvailable.Should().BeTrue();
    }
}
