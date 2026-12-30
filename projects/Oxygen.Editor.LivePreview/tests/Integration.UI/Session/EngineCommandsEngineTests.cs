// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.LivePreview.Tests.TestSupport.Native;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.LivePreview.Integration.UI.Tests.Session;

/// <summary>The real engine takes typed lines from the editor, answers in its own words and tells which commands have run.</summary>
[TestClass]
[TestCategory("Integration")]
public sealed class EngineCommandsEngineTests : DroidNet.Tests.VisualUserInterfaceTests
{
    private const string Variable = "vtx.occlusion.enable";

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public Task TypedLineChangesAVariableOfTheEngine() => EnqueueAsync(async () =>
    {
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(this.TestContext.CancellationToken);
        timeout.CancelAfter(TimeSpan.FromSeconds(60));
        var commands = (await SharedEngine.EnsureRunningAsync(timeout.Token).ConfigureAwait(true)).Commands;
        await UntilAvailableAsync(commands, timeout.Token).ConfigureAwait(true);
        var before = await ReadAsync(commands, timeout.Token).ConfigureAwait(true);
        var told = new TaskCompletionSource<RanCommand>(TaskCreationOptions.RunContinuationsAsynchronously);
        commands.CommandRan += OnCommandRan;
        try
        {
            var wanted = before ? "false" : "true";
            var answer = await RunLineAsync(commands, $"{Variable} {wanted}", timeout.Token).ConfigureAwait(true);

            _ = answer.Error.Should().BeNull();
            _ = answer.Data!["commands"]!.AsArray().Should().ContainSingle();
            _ = (await told.Task.WaitAsync(timeout.Token).ConfigureAwait(true)).Arguments["name"]!.GetValue<string>().Should().Be(Variable);
            _ = (await ReadAsync(commands, timeout.Token).ConfigureAwait(true)).Should().Be(!before);

            var refused = await RunLineAsync(commands, $"{Variable} {(before ? "true" : "false")}; foobar", timeout.Token).ConfigureAwait(true);
            _ = refused.Error.Should().NotBeNull();
            _ = (await ReadAsync(commands, timeout.Token).ConfigureAwait(true)).Should().Be(!before, "a wrong name leaves nothing of the line done");
        }
        finally
        {
            commands.CommandRan -= OnCommandRan;
            _ = await RunLineAsync(commands, $"{Variable} {(before ? "true" : "false")}", timeout.Token).ConfigureAwait(true);
        }

        void OnCommandRan(object? sender, CommandRanEventArgs args)
        {
            if (args.Commands.FirstOrDefault(static command => string.Equals(command.Name, "cvar.set", StringComparison.Ordinal)) is { } set)
            {
                _ = told.TrySetResult(set);
            }
        }
    });

    private static Task<EngineAnswer> RunLineAsync(IEngineCommands commands, string line, CancellationToken cancellationToken)
        => commands.RunAsync("cmd.run", new JsonObject { ["line"] = line }, cancellationToken);

    private static async Task<bool> ReadAsync(IEngineCommands commands, CancellationToken cancellationToken)
        => (await commands.RunAsync("cvar.get", new JsonObject { ["name"] = Variable }, cancellationToken).ConfigureAwait(true)).Data!["value"]!.GetValue<bool>();

    private static async Task UntilAvailableAsync(IEngineCommands commands, CancellationToken cancellationToken)
    {
        var available = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        commands.AvailabilityChanged += OnChanged;
        try
        {
            if (!commands.IsAvailable)
            {
                await available.Task.WaitAsync(cancellationToken).ConfigureAwait(true);
            }
        }
        finally
        {
            commands.AvailabilityChanged -= OnChanged;
        }

        void OnChanged(object? sender, EventArgs args) => available.TrySetResult();
    }
}
