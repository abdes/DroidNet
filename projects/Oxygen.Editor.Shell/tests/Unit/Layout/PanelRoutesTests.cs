// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Docking;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Workspace;
using DroidNet.Routing;
using Moq;
using Oxygen.Editor.Shell.Layout;

namespace Oxygen.Editor.Shell.Unit.Tests.Layout;

/// <summary>A panel has a route as long as it is open, and a closed one is opened through a new route.</summary>
[TestClass]
public sealed class PanelRoutesTests : IDisposable
{
    private readonly Docker docker = new(new FixedDockingHost(_ => { }));
    private readonly Mock<IRouter> router = new();
    private readonly Mock<INavigationContext> context = new();
    private readonly List<IActiveRoute> open = [];
    private readonly List<RouteChangeItem> navigated = [];
    private readonly PanelRoutes sut;

    public PanelRoutesTests()
    {
        var window = Mock.Of<IActiveRoute>(route => route.Children == this.open);
        _ = this.context.SetupGet(value => value.State).Returns(Mock.Of<IRouterState>(state => state.RootNode == window));

        // As the window's router does: a deleted route is gone, and an added one makes its panel.
        _ = this.router.Setup(value => value.NavigateAsync(It.IsAny<IList<RouteChangeItem>>(), It.IsAny<PartialNavigation>()))
            .Callback<IList<RouteChangeItem>, PartialNavigation>((changes, options) =>
            {
                _ = options.RelativeTo.Should().BeSameAs(window);
                foreach (var change in changes)
                {
                    this.navigated.Add(change);
                    if (change.ChangeAction == RouteChangeAction.Add)
                    {
                        this.Open(change.Outlet.Name);
                    }
                    else
                    {
                        _ = this.open.RemoveAll(route => route.Outlet == change.Outlet);
                    }
                }
            })
            .Returns(Task.CompletedTask);
        this.sut = new PanelRoutes(this.router.Object, this.context.Object, this.docker);
    }

    [TestCleanup]
    public void Dispose()
    {
        this.sut.Dispose();
        this.docker.Dispose();
    }

    [TestMethod]
    public async Task RemoveClosed_DeletesTheRoutesOfClosedPanelsAlone()
    {
        this.Open("cook");
        this.Open("log");
        this.docker.FindDockable("cook")!.Dispose();

        await this.sut.RemoveClosedAsync().ConfigureAwait(false);

        var change = this.navigated.Should().ContainSingle().Subject;
        _ = change.ChangeAction.Should().Be(RouteChangeAction.Delete);
        _ = change.Outlet.Name.Should().Be("cook");
    }

    [TestMethod]
    public async Task RemoveClosed_WithAllPanelsOpen_DoesNotNavigate()
    {
        this.Open("cook");

        await this.sut.RemoveClosedAsync().ConfigureAwait(false);

        _ = this.navigated.Should().BeEmpty();
    }

    [TestMethod]
    public async Task Open_APanelWhoseRouteIsStillThere_ReplacesTheRoute()
    {
        this.Open("cook");
        this.docker.FindDockable("cook")!.Dispose();

        _ = (await this.sut.OpenAsync("cook", typeof(object)).ConfigureAwait(false)).Should().BeTrue();

        _ = this.navigated.Select(change => change.ChangeAction).Should().Equal(RouteChangeAction.Delete, RouteChangeAction.Add);
        _ = this.docker.FindDockable("cook").Should().NotBeNull();
    }

    [TestMethod]
    public async Task Open_AnOpenPanel_DoesNotNavigate()
    {
        this.Open("cook");

        _ = (await this.sut.OpenAsync("cook", typeof(object)).ConfigureAwait(false)).Should().BeTrue();

        _ = this.navigated.Should().BeEmpty();
    }

    [TestMethod]
    public async Task Open_BeforeTheWindowNavigates_OpensNothing()
    {
        _ = this.context.SetupGet(value => value.State).Returns((IRouterState?)null);

        _ = (await this.sut.OpenAsync("cook", typeof(object)).ConfigureAwait(false)).Should().BeFalse();

        _ = this.navigated.Should().BeEmpty();
    }

    private void Open(string panelId)
    {
        _ = this.docker.CreateDockable<Dockable>(panelId);
        var route = new Mock<IActiveRoute>();
        _ = route.SetupGet(value => value.Outlet).Returns(panelId);
        this.open.Add(route.Object);
    }
}
