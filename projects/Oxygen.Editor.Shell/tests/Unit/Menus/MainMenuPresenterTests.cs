// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Aura.Windowing;
using DroidNet.Controls.Menus;
using Microsoft.UI;
using Moq;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;
using Oxygen.Editor.Shell.Menus;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Shell.Unit.Tests.Menus;

/// <summary>The main menu of a workspace window lists its panels and shows the one that is chosen.</summary>
[TestClass]
public sealed class MainMenuPresenterTests
{
    private static readonly WindowId Window = new(7);

    private readonly IMenuSource menu = new MainMenuProvider().CreateMenuSource();
    private readonly Mock<IPlacementService> placement = new();
    private readonly Mock<ICommandService> commands = new();

    /// <summary>View has one item for each panel of which a session has one, in the order of the features.</summary>
    [TestMethod]
    public void ViewListsThePanels()
    {
        this.Present();

        var view = this.menu.Items.Should().ContainSingle().Subject;
        _ = view.Text.Should().Be("View");
        _ = view.SubItems.Select(static item => item.Text).Should().StartWith(["Problems", "Output"]).And.HaveCount(4, "a line and Reset Layout follow");
    }

    /// <summary>Choosing a panel shows it, whether it is closed or not.</summary>
    /// <returns>A task for the test.</returns>
    [TestMethod]
    public async Task ChoosingAPanelShowsIt()
    {
        _ = this.placement.Setup(value => value.ShowPanelAsync("log", It.IsAny<WindowPlacement>())).ReturnsAsync(value: true);
        this.Present();

        await this.ChooseAsync("Output").ConfigureAwait(false);

        this.placement.Verify(value => value.ShowPanelAsync("log", It.IsAny<WindowPlacement>()), Times.Once);
    }

    /// <summary>The last item brings back the first layout.</summary>
    /// <returns>A task for the test.</returns>
    [TestMethod]
    public async Task ResetLayoutRunsItsCommand()
    {
        this.Present();

        await this.ChooseAsync("Reset Layout").ConfigureAwait(false);

        this.commands.Verify(static value => value.ExecuteAsync(ShellCommands.ResetLayout.Id, null), Times.Once);
    }

    /// <summary>A panel that cannot be shown does not end the editor.</summary>
    /// <returns>A task for the test.</returns>
    [TestMethod]
    public async Task PanelThatCannotBeShownIsNoFailureOfTheMenu()
    {
        _ = this.placement.Setup(value => value.ShowPanelAsync("log", It.IsAny<WindowPlacement>())).ThrowsAsync(new InvalidOperationException("no route"));
        this.Present();

        var choose = () => this.ChooseAsync("Output");

        _ = await choose.Should().NotThrowAsync().ConfigureAwait(false);
    }

    private Task ChooseAsync(string title)
        => ((IAsyncRelayCommand)this.menu.Items[0].SubItems.Single(item => string.Equals(item.Text, title, StringComparison.Ordinal)).Command!).ExecuteAsync(parameter: null);

    private void Present()
    {
        var managed = Mock.Of<IManagedWindow>(window => window.MenuSource == this.menu);
        var windows = Mock.Of<IWindowManagerService>(manager => manager.GetWindow(Window) == managed);
        var contributions = new ContributionRegistry(
            [
                new PanelDescriptor("problems", "Problems", typeof(object)),
                new PanelDescriptor("log", "Output", typeof(object)),
                new PanelDescriptor("many", "Many", typeof(object)) { Multiplicity = PanelMultiplicity.Multiple },
            ],
            []);
        _ = new MainMenuPresenter(windows, Window, contributions, this.placement.Object, this.commands.Object);
    }
}
