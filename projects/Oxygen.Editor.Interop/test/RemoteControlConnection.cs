// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Oxygen.Editor.Interop.Tests;

/// <summary>Sends commands to the engine of this process, as another program would.</summary>
internal sealed class RemoteControlConnection : IDisposable
{
    private readonly TcpClient connection;
    private readonly StreamReader reader;
    private readonly StreamWriter writer;
    private int lastId;

    private RemoteControlConnection(TcpClient connection)
    {
        this.connection = connection;
        this.reader = new StreamReader(connection.GetStream());
        this.writer = new StreamWriter(connection.GetStream()) { AutoFlush = true, NewLine = "\n" };
    }

    /// <summary>Gets the file that tells where the engine of this process listens; it exists while it does.</summary>
    public static string DiscoveryFile { get; } = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "Oxygen",
        "control",
        Environment.ProcessId.ToString(CultureInfo.InvariantCulture) + ".json");

    /// <summary>Connects to the engine of this process, which must run.</summary>
    /// <param name="cancellationToken">Cancels the connection.</param>
    /// <returns>The connection.</returns>
    public static async Task<RemoteControlConnection> OpenAsync(CancellationToken cancellationToken)
    {
        using var endpoint = JsonDocument.Parse(await File.ReadAllTextAsync(DiscoveryFile, cancellationToken).ConfigureAwait(false));
        var tcp = new TcpClient();
        await tcp.ConnectAsync(IPAddress.Loopback, endpoint.RootElement.GetProperty("port").GetInt32(), cancellationToken).ConfigureAwait(false);
        var result = new RemoteControlConnection(tcp);
        _ = await result.RunAsync(
            "rpc.hello",
            new JsonObject { ["token"] = endpoint.RootElement.GetProperty("token").GetString(), ["client"] = "Interop tests", ["json"] = true },
            cancellationToken).ConfigureAwait(false);
        return result;
    }

    /// <summary>Runs a command and gets the values of its answer.</summary>
    /// <param name="command">The name of the command.</param>
    /// <param name="arguments">Its arguments.</param>
    /// <param name="cancellationToken">Stops waiting for the answer.</param>
    /// <returns>The values.</returns>
    /// <exception cref="InvalidOperationException">The command failed.</exception>
    public async Task<JsonNode?> RunAsync(string command, JsonObject? arguments, CancellationToken cancellationToken)
    {
        var request = new JsonObject { ["jsonrpc"] = "2.0", ["id"] = ++this.lastId, ["method"] = command, ["params"] = arguments ?? new JsonObject() };
        await this.writer.WriteLineAsync(request.ToJsonString().AsMemory(), cancellationToken).ConfigureAwait(false);
        while (await this.reader.ReadLineAsync(cancellationToken).ConfigureAwait(false) is { } line)
        {
            var answer = JsonNode.Parse(line)!;
            if (answer["id"]?.GetValue<int>() != this.lastId)
            {
                continue;
            }

            return answer["error"] is { } error ? throw new InvalidOperationException(error.ToJsonString()) : answer["result"];
        }

        throw new InvalidOperationException("The engine has closed the connection.");
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.writer.Dispose();
        this.reader.Dispose();
        this.connection.Dispose();
    }
}
