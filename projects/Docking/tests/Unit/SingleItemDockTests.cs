// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Tests.Mocks;
using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Tests;

[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory(nameof(SingleItemDock))]
public sealed class SingleItemDockTests : IDisposable
{
    private readonly Docker docker = new(new TestDockingHost());

    [TestCleanup]
    public void Dispose() => this.docker.Dispose();

    [TestMethod]
    public void AddDockable_WhenDockIsEmpty_ShouldAddDockable()
    {
        // Arrange
        var dock = this.docker.CreateDock<SingleItemDock>();
        var panel = this.docker.CreateDockable<Dockable>("panel");

        // Act
        dock.AdoptDockable(panel);

        // Assert
        _ = dock.Dockables.Should()
            .ContainSingle()
            .Which.Should()
            .Be(panel, "we added it to the dock");
    }

    [TestMethod]
    public void AddDockable_WhenDockIsNotEmpty_ShouldThrowInvalidOperationException()
    {
        var act = () =>
        {
            // Arrange
            using var dock = this.docker.CreateDock<SingleItemDock>();
            dock.AdoptDockable(this.docker.CreateDockable<Dockable>("first"));

            // Act
            dock.AdoptDockable(this.docker.CreateDockable<Dockable>("second"));
        };

        // Assert
        _ = act.Should().Throw<InvalidOperationException>();
    }
}
