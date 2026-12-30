// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using AwesomeAssertions;
using Json.Schema;
using Oxygen.Editor.Runtime.Player;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Runtime.Tests;

/// <summary>Checks the launch file the editor writes for the player and the discovery file it reads back.</summary>
[TestClass]
public sealed class PlayerLaunchFileTests
{
    private static readonly string PlayerSchemaPath = Path.Combine(AppContext.BaseDirectory, "Schemas", "oxygen.player-launch.schema.json");

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public async Task WriteAsync_WritesEveryFieldInTheSchemaShapeAndOwnsThePlayer()
    {
        var folder = Path.Combine(Path.GetTempPath(), "oxygen-launch-file-tests", Guid.NewGuid().ToString("N"));
        var path = Path.Combine(folder, "play", "launch.json");
        try
        {
            var launch = new PlayerLaunchFile(
                (string[])[@"C:\Project\.cooked\generations\a", @"C:\Project\.cooked\generations\b"],
                "/Content/Scenes/Level.oscene",
                new Dictionary<string, string>(StringComparer.Ordinal) { ["Content"] = @"C:\Project\Content" },
                new PlayerLaunchWindow("Level - Oxygen Player", PlayerWindowMode.Borderless, 1600, 900));

            await launch.WriteAsync(path, this.TestContext.CancellationToken).ConfigureAwait(false);

            using var document = JsonDocument.Parse(await File.ReadAllTextAsync(path, this.TestContext.CancellationToken).ConfigureAwait(false));
            var root = document.RootElement;
            _ = JsonSchema.FromText(await File.ReadAllTextAsync(PlayerSchemaPath, this.TestContext.CancellationToken).ConfigureAwait(false)).Evaluate(root).IsValid.Should().BeTrue("the installed player checks the file with this schema, and ends when it refuses it");
            _ = root.GetProperty("schema_version").GetInt32().Should().Be(PlayerLaunchFile.Version);
            _ = root.GetProperty("mounts").EnumerateArray().Select(static mount => mount.GetString()).Should()
                .Equal(@"C:\Project\.cooked\generations\a", @"C:\Project\.cooked\generations\b");
            _ = root.GetProperty("scene").GetString().Should().Be("/Content/Scenes/Level.oscene");
            _ = root.GetProperty("source_mounts").GetProperty("Content").GetString().Should().Be(@"C:\Project\Content");
            _ = root.TryGetProperty("script_source_roots", out _).Should().BeFalse();
            var window = root.GetProperty("window");
            _ = window.GetProperty("title").GetString().Should().Be("Level - Oxygen Player");
            _ = window.GetProperty("mode").GetString().Should().Be("borderless");
            _ = window.GetProperty("width").GetInt32().Should().Be(1600);
            _ = window.GetProperty("height").GetInt32().Should().Be(900);
            _ = root.GetProperty("control").GetProperty("exit_when_owner_leaves").GetBoolean().Should().BeTrue();
            _ = File.Exists(path + ".tmp").Should().BeFalse();
        }
        finally
        {
            if (Directory.Exists(folder))
            {
                Directory.Delete(folder, recursive: true);
            }
        }
    }

    /// <summary>The player refuses any other version, so an engine that moves on fails here and not at Play.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Version_IsTheOneOfTheInstalledPlayer()
    {
        using var schema = JsonDocument.Parse(await File.ReadAllTextAsync(PlayerSchemaPath, this.TestContext.CancellationToken).ConfigureAwait(false));

        var version = schema.RootElement.GetProperty("properties").GetProperty("schema_version").GetProperty("const").GetInt32();

        _ = version.Should().Be(PlayerLaunchFile.Version);
    }

    [TestMethod]
    public void TryRead_ReadsACompleteDiscoveryFileOnly()
    {
        var folder = Path.Combine(Path.GetTempPath(), "oxygen-discovery-tests", Guid.NewGuid().ToString("N"));
        _ = Directory.CreateDirectory(folder);
        try
        {
            var path = Path.Combine(folder, "4242.json");
            _ = RemoteControlEndpoint.TryRead(path).Should().BeNull("the server has not written it yet");

            File.WriteAllText(path, """{ "protocol": 1, "pid": 4242, "po""");
            _ = RemoteControlEndpoint.TryRead(path).Should().BeNull("the server is still writing it");

            File.WriteAllText(path, """{ "protocol": 1, "pid": 4242, "port": 50513, "token": "abc" }""");
            _ = RemoteControlEndpoint.TryRead(path).Should().Be(new RemoteControlEndpoint(50513, "abc"));

            File.WriteAllText(path, """{ "protocol": 2, "pid": 4242, "port": 50513, "token": "abc" }""");
            var read = () => RemoteControlEndpoint.TryRead(path);
            _ = read.Should().Throw<RemoteControlException>().WithMessage("*protocol 2*");
        }
        finally
        {
            Directory.Delete(folder, recursive: true);
        }
    }
}
