// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Tests.Mocks;
using DroidNet.Docking.Workspace;
using Windows.Foundation;

namespace DroidNet.Docking.Tests;

[TestClass]
public sealed class DockPanelViewModelTests
{
    [TestMethod]
    public void ActivationSynchronizesTheModelAndResumesAfterReactivation()
    {
        using var docker = new Docker(new TestDockingHost());
        var dock = docker.CreateDock<ToolDock>();
        var browser = docker.CreateDockable<Dockable>("browser");
        var logs = docker.CreateDockable<Dockable>("logs");
        var cooking = docker.CreateDockable<Dockable>("cooking");
        dock.AdoptDockable(browser);
        dock.AdoptDockable(logs);
        dock.AdoptDockable(cooking);
        var anchor = new AnchorBottom();
        try
        {
            docker.Dock(dock, anchor);
            anchor = null;
        }
        finally
        {
            anchor?.Dispose();
        }

        browser.IsActive = true;
        var model = new DockPanelViewModel(dock) { IsActive = true };
        try
        {
            cooking.IsActive = true;
            _ = model.ActiveDockable.Should().Be(cooking);
            _ = dock.Dockables.Count(value => value.IsActive).Should().Be(1);
            model.ActiveDockable = logs;
            _ = dock.ActiveDockable.Should().Be(logs);
            _ = dock.Dockables.Count(value => value.IsActive).Should().Be(1);
            model.IsActive = false;
            browser.IsActive = true;
            _ = model.ActiveDockable.Should().Be(logs);
            model.IsActive = true;
            _ = model.ActiveDockable.Should().Be(browser);
        }
        finally
        {
            model.IsActive = false;
        }
    }

    [TestMethod]
    public void OnSizeChanged_TellsTheDockerWhatChanged()
    {
        using var workspace = new TestWorkspace();
        var dock = workspace.Dock(AnchorPosition.Left, "panel");
        var changes = 0;
        workspace.Docker.LayoutChanged += (_, args) => changes += args.Reason is LayoutChangeReason.Resize ? 1 : 0;
        var model = new DockPanelViewModel(dock);

        model.OnSizeChanged(new Size(250, 400));
        _ = dock.Width.Should().Be(new Width(250));
        _ = dock.Height.Should().Be(new Height(400));

        // Docks have whole pixels, so a part of one is no other size.
        model.OnSizeChanged(new Size(250.4, 400));
        _ = changes.Should().Be(1);

        model.OnSizeChanged(new Size(250.4, 300));
        _ = dock.Width.Should().Be(new Width(250));
        _ = dock.Height.Should().Be(new Height(300));
        _ = changes.Should().Be(2);
    }
}
