// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Runtime.Engine;

/// <content>Connects to the engine's remote control and handles the commands that have run.</content>
public sealed partial class EngineService
{
    private readonly EngineCommands commands;
    [SuppressMessage("Usage", "CA2213:Disposable fields should be disposed", Justification = "DisconnectCommandsAsync disposes it, which every shutdown awaits.")]
    private CancellationTokenSource? connection;
    private Task connecting = Task.CompletedTask;

    /// <inheritdoc/>
    public IEngineCommands Commands => this.commands;

    // The engine draws without its remote control, so a connection that fails is logged and stops nothing. The
    // connection lives until the shutdown calls it off, or until the engine closes it.
    private async Task ConnectCommandsAsync(EngineSession running)
    {
        var context = SynchronizationContext.Current;
        using var lifetime = new CancellationTokenSource();
        this.connection = lifetime;
        try
        {
            var client = await running.ConnectAsync(lifetime.Token).ConfigureAwait(true);
            await using var closing = client.ConfigureAwait(true);
            var closed = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            client.Disconnected += (_, _) => closed.TrySetResult();
            client.EventReceived += (_, args) => Post(() => this.OnCommandEvent(running, args.Event));
            await client.SubscribeAsync((string[])[RemoteEvent.CommandTopic], lifetime.Token).ConfigureAwait(true);
            this.commands.Connect(client);
            this.LogCommandsConnected();
            await closed.Task.WaitAsync(lifetime.Token).ConfigureAwait(true);
        }
        catch (OperationCanceledException) when (lifetime.IsCancellationRequested)
        {
            // The engine is being shut down.
        }
        catch (Exception exception) when (exception is RemoteControlException or EngineCommandException)
        {
            this.LogCommandsUnavailable(exception);
        }
        finally
        {
            this.connection = null;
            this.commands.Disconnect();
        }

        void Post(Action action)
        {
            if (context is null)
            {
                action();
                return;
            }

            context.Post(static state => ((Action)state!)(), action);
        }
    }

    // The event comes after the frame in which the command ran, and a frame takes its variables first, so the next one
    // shows what the command has changed.
    private void OnCommandEvent(EngineSession running, RemoteEvent received)
    {
        if (!this.commands.IsAvailable || !ReferenceEquals(running, this.session))
        {
            return;
        }

        if (this.State is EngineServiceState.Running)
        {
            running.RenderPanesOnce();
        }

        this.commands.Observe(received);
    }

    // Who typed the line is told what the shutdown could not release.
    private async Task QuitAsync()
    {
        try
        {
            await this.ShutdownAsync().ConfigureAwait(true);
        }
        catch (AggregateException exception)
        {
            throw new EngineCommandException(EngineCommandException.ConnectionClosedCode, exception.Message, data: null);
        }
    }

    private async Task DisconnectCommandsAsync()
    {
        if (this.connection is { } current)
        {
            await current.CancelAsync().ConfigureAwait(true);
        }

        await this.connecting.ConfigureAwait(true);
    }
}
