// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Composition;
using DroidNet.Controls.OutputConsole.Model;
using DroidNet.TestHelpers;
using DryIoc;
using Microsoft.Extensions.Logging;
using Moq;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.LivePreview.Play;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Output.Unit.Tests;

/// <summary>The Output module contributes its panel and follows the player's output from the window's start.</summary>
[TestClass]
public sealed class OutputModuleTests
{
    /// <summary>The module contributes the Output panel over its view model.</summary>
    [TestMethod]
    public void ContributesTheOutputPanel()
    {
        var panel = new OutputModule().Panels.Should().ContainSingle().Subject;

        _ = panel.Id.Should().Be(OutputModule.PanelId);
        _ = panel.ViewModelType.Should().Be<OutputViewModel>();
    }

    /// <summary>An activated window shows the player's output before the panel is ever shown.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task ActivatedWindowFollowsThePlayerBeforeThePanelShows()
    {
        var log = new Mock<IPlayerLog>();
        var buffer = new OutputLogBuffer(new SubsystemMap((KeyValuePair<string, string>[])[new(OutputModule.PlayerSource, "Player")]));
        using var host = HostContainer.Create();
        var root = ScopeFactory.CreateRoot(host);
        await using var rootLifetime = root.ConfigureAwait(false);

        _ = new ScopeFactory().Create<IWindowLayer>(
            root,
            (IScopeModule<IWindowLayer>[])[new OutputModule()],
            window =>
            {
                window.RegisterInstance(log.Object);
                window.RegisterInstance(buffer);
                window.RegisterInstance(Mock.Of<IEngineLineLog>());
                window.RegisterInstance(Mock.Of<IPlacementService>());
            });
        log.Raise(player => player.LogReceived += null, new PlayerLogEventArgs(DateTimeOffset.Now, LogLevel.Information, channel: null, "started"));

        _ = buffer.Should().ContainSingle().Which.Source.Should().Be(OutputModule.PlayerSource);
    }
}
