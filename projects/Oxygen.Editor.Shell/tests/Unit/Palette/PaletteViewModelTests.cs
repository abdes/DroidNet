// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.UI;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Palette;
using Windows.System;

namespace Oxygen.Editor.Shell.Unit.Tests.Palette;

/// <summary>The palette completes a line, gives it to its source and goes, by one rule for every line.</summary>
[TestClass]
public sealed class PaletteViewModelTests
{
    private static readonly WindowId Window = new(7);

    /// <summary>Its key works while the cursor is in a text field, and only the palette's does.</summary>
    [TestMethod]
    public void CommandPalette_IsTheOneKeyThatWorksInText()
    {
        var gesture = ShellCommands.CommandPalette.KeyGestures.Should().ContainSingle().Subject;

        _ = gesture.Key.Should().Be(VirtualKey.P);
        _ = gesture.Modifiers.Should().Be(VirtualKeyModifiers.Control | VirtualKeyModifiers.Shift);
        _ = ShellCommands.All.Where(static command => command.KeyGestures.Any(static key => key.WorksInText)).Should().Equal(ShellCommands.CommandPalette);
    }

    /// <summary>Typing a part, taking the name, then a value and Enter give the source the full line.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task CompletedLine_GoesToTheSourceAndThePaletteGoes()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);

        fixture.Type("contact");
        fixture.Palette.Take();
        _ = fixture.Palette.Line.Should().Be("vtx.contact ");
        fixture.Type(fixture.Palette.Line + "false");
        fixture.Palette.Enter();

        _ = fixture.Source.Ran.Should().Equal("vtx.contact false");
        _ = fixture.Palette.IsOpen.Should().BeFalse();
    }

    /// <summary>The source gets the line while the palette still holds where its lines go.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Line_RunsBeforeThePaletteLetsItsSourceGo()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);

        fixture.Type("gfx.vsync false");
        fixture.Palette.Enter();

        _ = fixture.Source.WasOpenWhenRun.Should().BeTrue();
        _ = fixture.Source.OpenCount.Should().Be(0);
    }

    /// <summary>The command that shows the palette lets it go again. Nothing has run.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task CommandAgain_RunsNothing()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);
        fixture.Type("gfx.vsync false");

        await fixture.ToggleAsync().ConfigureAwait(false);

        _ = fixture.Palette.IsOpen.Should().BeFalse();
        _ = fixture.Source.Ran.Should().BeEmpty();
        _ = fixture.History.Lines.Should().BeEmpty();
    }

    /// <summary>Enter takes the row that the arrow keys have reached, and does not run the line yet.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task EnterOnARow_CompletesTheWord()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);
        fixture.Type("vtx");

        fixture.Palette.Move(-1);
        fixture.Palette.Enter();

        _ = fixture.Palette.Line.Should().Be("vtx.fog ", "up from the line reaches the last row");
        _ = fixture.Palette.Cursor.Should().Be(8);
        _ = fixture.Source.Ran.Should().BeEmpty();
    }

    /// <summary>The arrow keys go through the rows for what was typed, and round from the last to the first.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task ArrowKeys_GoThroughTheRows()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);
        fixture.Type("vtx");
        var reached = new List<string>();

        for (var press = 0; press < 3; press++)
        {
            fixture.Palette.Move(1);
            reached.Add(fixture.Palette.Rows[fixture.Palette.SelectedIndex].Entry.Name);
        }

        _ = reached.Should().Equal("vtx.contact", "vtx.fog", "vtx.contact");
    }

    /// <summary>An empty line offers the last lines typed, the latest first and each only once, then every name.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task EmptyLine_OffersTheLinesTypedBeforeAndEveryName()
    {
        using var fixture = new Fixture();
        foreach (var line in new[] { "one", "two", "one" })
        {
            fixture.History.Add(line);
        }

        await fixture.ToggleAsync().ConfigureAwait(false);

        _ = fixture.Palette.Rows.Select(static row => row.Entry.Name).Should().Equal("one", "two", "vtx.contact", "vtx.fog");
        fixture.Palette.Choose(fixture.Palette.Rows[1]);
        _ = fixture.Source.Ran.Should().Equal("two");
        _ = fixture.History.Lines.Should().Equal("one", "two");
    }

    /// <summary>Down goes from an empty line to its rows, where Enter runs a line typed before and completes a name.</summary>
    /// <param name="downs">How often Down is pressed.</param>
    /// <param name="line">The line then.</param>
    /// <param name="ran">The lines that ran.</param>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    [DataRow(1, "", new[] { "one" })]
    [DataRow(2, "vtx.contact ", new string[0])]
    public async Task DownOnAnEmptyLine_ReachesItsRows(int downs, string line, string[] ran)
    {
        using var fixture = new Fixture();
        fixture.History.Add("one");
        await fixture.ToggleAsync().ConfigureAwait(false);

        for (var press = 0; press < downs; press++)
        {
            fixture.Palette.Move(1);
        }

        fixture.Palette.Enter();

        _ = fixture.Palette.Line.Should().Be(line);
        _ = fixture.Source.Ran.Should().Equal(ran);
    }

    /// <summary>The arrow keys bring the lines typed before into an empty line.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task ArrowKeys_BringTheLinesTypedBefore()
    {
        using var fixture = new Fixture();
        fixture.History.Add("one");
        fixture.History.Add("two");
        await fixture.ToggleAsync().ConfigureAwait(false);

        fixture.Palette.Move(-1);
        _ = fixture.Palette.Line.Should().Be("two");
        fixture.Palette.Move(-1);
        _ = fixture.Palette.Line.Should().Be("one");
        fixture.Palette.Move(1);
        fixture.Palette.Move(1);
        _ = fixture.Palette.Line.Should().BeEmpty();
    }

    /// <summary>An entry that opens something does so in the palette's window, once the palette is gone, and no line runs.</summary>
    /// <param name="typed">What was typed before Enter.</param>
    /// <param name="reached">Whether the arrow keys have reached the entry; its whole name needs no arrow key.</param>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    [DataRow("too", true)]
    [DataRow("tool box", false)]
    public async Task EntryThatOpens_OpensInTheWindowAndRunsNothing(string typed, bool reached)
    {
        using var fixture = new Fixture();
        var opened = new List<(WindowId Window, bool WasOpen)>();
        fixture.Source.Opening = new PaletteEntry("Tool box", string.Empty) { Open = window => opened.Add((window, fixture.Palette.IsOpen)) };
        await fixture.ToggleAsync().ConfigureAwait(false);

        fixture.Type(typed);
        if (reached)
        {
            fixture.Palette.Move(1);
        }

        fixture.Palette.Enter();

        _ = opened.Should().Equal((Window, false));
        _ = fixture.Source.Ran.Should().BeEmpty();
        _ = fixture.History.Lines.Should().BeEmpty();
    }

    /// <summary>While no line can run, the palette says why and takes nothing.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task SourceTakesNoLines_NothingRuns()
    {
        using var fixture = new Fixture();
        await fixture.ToggleAsync().ConfigureAwait(false);
        fixture.Type("gfx.vsync false");

        fixture.Source.Stop("The engine has stopped");
        fixture.Palette.Enter();

        _ = fixture.Palette.Prompt.Should().Be("The engine has stopped");
        _ = fixture.Palette.Rows.Should().BeEmpty();
        _ = fixture.Palette.IsOpen.Should().BeTrue();
        _ = fixture.Source.Ran.Should().BeEmpty();
    }

    /// <summary>A window whose session has no source has no palette.</summary>
    [TestMethod]
    public void WithoutASource_TheCommandCannotRun()
    {
        var commands = new Mock<ICommandService>();
        _ = commands.Setup(static value => value.Register(It.IsAny<ICommandHandler>())).Returns(Mock.Of<IDisposable>());
        using var palette = new PaletteViewModel(default, commands.Object, new PaletteHistory(new KeptStates(Mock.Of<IEditorSettingsManager>())));

        _ = palette.CanExecute(ShellCommands.CommandPalette.Id).Should().BeFalse();
    }

    private sealed class Fixture : IDisposable
    {
        public Fixture()
        {
            var commands = new Mock<ICommandService>();
            _ = commands.Setup(static value => value.Register(It.IsAny<ICommandHandler>())).Returns(Mock.Of<IDisposable>());
            this.Palette = new PaletteViewModel(Window, commands.Object, this.History, this.Source);
        }

        public TestPaletteSource Source { get; } = new("vtx.contact", "vtx.fog");

        public PaletteHistory History { get; } = new(new KeptStates(Mock.Of<IEditorSettingsManager>()));

        public PaletteViewModel Palette { get; }

        public Task ToggleAsync() => this.Palette.ExecuteAsync(ShellCommands.CommandPalette.Id);

        public void Type(string line) => this.Palette.Edit(line, line.Length);

        public void Dispose() => this.Palette.Dispose();
    }
}
