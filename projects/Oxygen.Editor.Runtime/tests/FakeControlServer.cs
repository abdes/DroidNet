// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>A loopback server that accepts one client and lets a test read and write its lines.</summary>
internal sealed class FakeControlServer : IAsyncDisposable
{
    // A message that never comes fails its test, and does not hang the run.
    private static readonly TimeSpan Limit = TimeSpan.FromSeconds(10);

    private readonly TcpListener listener;
    private readonly Task<TcpClient> accepting;
    private StreamReader? reader;
    private StreamWriter? writer;
    private TcpClient? connection;

    private FakeControlServer(TcpListener listener, CancellationToken cancellationToken)
    {
        this.listener = listener;
        this.accepting = listener.AcceptTcpClientAsync(cancellationToken).AsTask();
    }

    public int Port => ((IPEndPoint)this.listener.LocalEndpoint).Port;

    public static Task<FakeControlServer> StartAsync(CancellationToken cancellationToken)
    {
        var loopback = new TcpListener(IPAddress.Loopback, 0);
        loopback.Start();
        return Task.FromResult(new FakeControlServer(loopback, cancellationToken));
    }

    public async Task<JsonObject> ReadAsync()
    {
        await this.EnsureConnectedAsync().ConfigureAwait(false);
        var line = await this.reader!.ReadLineAsync().WaitAsync(Limit).ConfigureAwait(false) ?? throw new InvalidOperationException("The client closed the connection.");
        return JsonNode.Parse(line)!.AsObject();
    }

    public Task ReplyAsync(JsonObject request, JsonObject result)
        => this.SendAsync(new JsonObject { ["jsonrpc"] = "2.0", ["id"] = request["id"]!.DeepClone(), ["result"] = result });

    public Task FailAsync(JsonObject request, int code, string message)
        => this.SendAsync(new JsonObject { ["jsonrpc"] = "2.0", ["id"] = request["id"]!.DeepClone(), ["error"] = new JsonObject { ["code"] = code, ["message"] = message } });

    public Task SendEventAsync(long sequence, string topic, JsonObject data)
        => this.SendAsync(new JsonObject
        {
            ["jsonrpc"] = "2.0",
            ["method"] = "rpc.event",
            ["params"] = new JsonObject { ["seq"] = sequence, ["frame"] = 1, ["topic"] = topic, ["data"] = data },
        });

    public async Task SendAsync(JsonObject message)
    {
        await this.EnsureConnectedAsync().ConfigureAwait(false);
        await this.writer!.WriteAsync(message.ToJsonString() + "\n").ConfigureAwait(false);
        await this.writer.FlushAsync().ConfigureAwait(false);
    }

    public async ValueTask DisposeAsync()
    {
        this.listener.Stop();
        this.reader?.Dispose();
        if (this.writer is not null)
        {
            await this.writer.DisposeAsync().ConfigureAwait(false);
        }

        if (this.connection is { } accepted)
        {
            accepted.Dispose();
        }
        else
        {
            try
            {
                (await this.accepting.ConfigureAwait(false)).Dispose();
            }
            catch (Exception exception) when (exception is SocketException or OperationCanceledException or ObjectDisposedException)
            {
                // No client connected.
            }
        }
    }

    private async Task EnsureConnectedAsync()
    {
        if (this.connection is not null)
        {
            return;
        }

        this.connection = await this.accepting.ConfigureAwait(false);
        var stream = this.connection.GetStream();
        this.reader = new StreamReader(stream, Encoding.UTF8, leaveOpen: true);
        this.writer = new StreamWriter(stream, new UTF8Encoding(encoderShouldEmitUTF8Identifier: false), leaveOpen: true);
    }
}
