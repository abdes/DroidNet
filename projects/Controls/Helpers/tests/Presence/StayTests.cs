// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;

namespace DroidNet.Controls.Tests.Presence;

/// <summary>
///     An element is told in pairs that it enters and leaves a place, in whatever order WinUI tells it.
/// </summary>
[ExcludeFromCodeCoverage]
[TestClass]
[TestCategory($"{nameof(Controls)} - Presence")]
public sealed class StayTests
{
    private readonly List<string> told = [];
    private readonly Stay sut;

    public StayTests()
    {
        this.sut = new Stay(() => this.told.Add("enter"), () => this.told.Add("leave"));
    }

    [TestMethod]
    public void ElementThatLeavesIsToldOnce()
    {
        this.sut.OnLoaded();
        this.sut.OnUnloaded(isLoaded: false);
        this.sut.OnUnloaded(isLoaded: false);

        _ = this.told.Should().Equal("enter", "leave");
    }

    [TestMethod]
    public void ElementLoadedElsewhereFirst_LeavesAndThenEnters()
    {
        this.sut.OnLoaded();

        // It goes to another window: the new place tells it first.
        this.sut.OnLoaded();
        this.sut.OnUnloaded(isLoaded: true);

        _ = this.told.Should().Equal("enter", "leave", "enter");
    }

    [TestMethod]
    public void ElementUnloadedFirst_LeavesAndThenEnters()
    {
        this.sut.OnLoaded();
        this.sut.OnUnloaded(isLoaded: false);
        this.sut.OnLoaded();

        _ = this.told.Should().Equal("enter", "leave", "enter");
    }

    [TestMethod]
    public void ElementThatWasNeverIn_IsNotToldThatItLeaves()
    {
        this.sut.OnUnloaded(isLoaded: false);

        _ = this.told.Should().BeEmpty();
    }
}
