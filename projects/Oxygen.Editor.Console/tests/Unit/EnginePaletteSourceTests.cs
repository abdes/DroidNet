// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Microsoft.UI;
using Moq;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.Testing;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Console.Unit.Tests;

/// <summary>The palette completes what the engine has told of itself, and asks it for nothing twice.</summary>
[TestClass]
public sealed class EnginePaletteSourceTests
{
    private const string Contact = "vtx.shadows.contact.enable";
    private const string Dialog = "Engine variables";

    /// <summary>A part of a name lists the names that hold it, those that begin with it first, each with its value.</summary>
    [TestMethod]
    public void Complete_PartOfAName_ListsTheNamesThatHoldIt()
    {
        using var fixture = new Fixture();

        var completion = fixture.Source.Complete("shadows", cursor: 7);

        _ = completion.Entries.Select(static entry => (entry.Name, entry.Detail)).Should().Equal(("shadows.dump", "command"), (Contact, "true"));
        _ = completion.Entries[1].Insertion.Should().Be(Contact + " ", "the values follow");
        _ = completion.Entries[1].Help.Should().Contain("Draw contact shadows");
    }

    /// <summary>With nothing typed yet, every command and every variable is there to choose from.</summary>
    [TestMethod]
    public void Complete_NothingTyped_ListsEveryName()
    {
        using var fixture = new Fixture();

        _ = fixture.Source.Complete(string.Empty, cursor: 0).Entries.Select(static entry => entry.Name)
            .Should().Equal(Dialog, "ngin.step", "shadows.dump", "vtx.fog.distance", "vtx.quality", Contact);
    }

    /// <summary>The dialog of the variables is there by its name, whose space belongs to it, and opens in the palette's window.</summary>
    /// <param name="line">What was typed.</param>
    [TestMethod]
    [DataRow("var")]
    [DataRow("engine")]
    [DataRow("Engine v")]
    [DataRow("engine variables")]
    public void Complete_NameOfTheDialog_OpensIt(string line)
    {
        using var fixture = new Fixture();
        var window = new WindowId(7);

        var entry = fixture.Source.Complete(line, line.Length).Entries.Should().ContainSingle().Subject;
        entry.Open!(window);

        _ = entry.Name.Should().Be(Dialog);
        fixture.Variables.Verify(value => value.ShowAsync(window, false), Times.Once());
    }

    /// <summary>After the name of a variable come the values it accepts, with the present one and the default.</summary>
    [TestMethod]
    public void Complete_AfterAVariable_ListsItsValues()
    {
        using var fixture = new Fixture();

        var completion = fixture.Source.Complete(Contact + " ", Contact.Length + 1);

        _ = completion.Entries.Select(static entry => (entry.Name, entry.Detail)).Should().Equal(("true", "default"), ("false", string.Empty));
        _ = completion.Note.Should().Contain("now true").And.Contain("default true");
    }

    /// <summary>A variable with limits tells them, and one with a few values lists those.</summary>
    [TestMethod]
    public void Complete_LimitsAndAllowedValues_AreTold()
    {
        using var fixture = new Fixture();

        _ = fixture.Source.Complete("vtx.fog.distance ", 17).Note.Should().Contain("0.1 to 1000");
        _ = fixture.Source.Complete("vtx.quality m", 13).Entries.Select(static entry => entry.Name).Should().Equal("medium");
    }

    /// <summary>What a command takes is asked for once, when its name was typed, in the order of its line.</summary>
    [TestMethod]
    public void Complete_AfterACommand_TellsItsParametersAndAsksOnce()
    {
        using var fixture = new Fixture();

        _ = fixture.Source.Complete("ngin.step ", 10).Note.Should().Be("ngin.step <frames>");
        _ = fixture.Source.Complete("ngin.step 6", 11).Note.Should().Be("ngin.step <frames>");

        _ = fixture.Editor.Requests.Count(static request => string.Equals(request.Name, "cmd.describe", StringComparison.Ordinal)).Should().Be(1);
    }

    /// <summary>Each command of a line is completed by itself, and the rest of the line stays.</summary>
    [TestMethod]
    public void Complete_SecondCommandOfALine_ReplacesOnlyItsWord()
    {
        using var fixture = new Fixture();
        const string line = "ngin.step 1; contact false";

        var completion = fixture.Source.Complete(line, cursor: 20);

        var entry = completion.Entries.Should().ContainSingle().Subject;
        _ = line.Remove(completion.Start, completion.Length).Insert(completion.Start, entry.Insertion).Should().Be($"ngin.step 1; {Contact} false");
    }

    /// <summary>Everything is known before the palette opens: opening it again asks the engine nothing.</summary>
    [TestMethod]
    public void Open_Again_AsksTheEngineNothing()
    {
        using var fixture = new Fixture();
        var asked = fixture.Editor.Requests.Count;

        for (var time = 0; time < 2; time++)
        {
            using var open = fixture.Source.Open();
            _ = fixture.Source.Complete("vtx", cursor: 3).Entries.Should().HaveCount(3);
        }

        _ = fixture.Editor.Requests.Should().HaveCount(asked);
    }

    /// <summary>A variable that somebody else sets shows its new value.</summary>
    [TestMethod]
    public void VariableSetFromElsewhere_ShowsItsNewValue()
    {
        using var fixture = new Fixture();
        var changes = 0;
        fixture.Source.Changed += (_, _) => changes++;

        fixture.Editor.SetFromElsewhere(Contact, JsonValue.Create(value: false));

        _ = fixture.Source.Complete(Contact + " ", Contact.Length + 1).Note.Should().Contain("now false");
        _ = changes.Should().BePositive();
    }

    /// <summary>The names are those of the engine that the line goes to, and nothing stays of one that has ended.</summary>
    [TestMethod]
    public void Complete_GameRuns_ListsTheNamesOfTheGame()
    {
        using var fixture = new Fixture();
        fixture.Game.AddCommand("ngin.session.begin", "Play a scene", "scene");
        fixture.Game.Start();

        _ = fixture.Source.Complete("ngin", 4).Entries.Select(static entry => entry.Name).Should().Equal("ngin.session.begin");

        fixture.Game.End();
        _ = fixture.Source.Complete("ngin", 4).Entries.Select(static entry => entry.Name).Should().Equal("ngin.step");
    }

    /// <summary>When the engine has stopped, the palette takes no line, and has none of its names.</summary>
    [TestMethod]
    public void EngineStopped_TakesNoLines()
    {
        using var fixture = new Fixture();

        fixture.Editor.End();

        _ = fixture.Source.TakesLines.Should().BeFalse();
        _ = fixture.Source.Complete("vtx", cursor: 3).Entries.Should().BeEmpty();
    }

    private sealed class Fixture : IDisposable
    {
        private readonly EngineConsoles consoles;

        public Fixture()
        {
            this.Editor.AddCommand("ngin.step", "Run frames, then pause", "frames");
            this.Editor.AddCommand("shadows.dump", "Tell about the shadow maps");
            this.Editor.AddVariable(Contact, "Draw contact shadows", JsonValue.Create(value: true), JsonValue.Create(value: true));
            this.Editor.AddVariable("vtx.fog.distance", "Where the fog begins", JsonValue.Create(20), JsonValue.Create(20));
            this.Editor.Limit("vtx.fog.distance", 0.1, 1000);
            this.Editor.AddVariable("vtx.quality", "How good it looks", JsonValue.Create("high")!, JsonValue.Create("high")!);
            this.Editor.Allow("vtx.quality", "low", "medium", "high");
            this.Editor.Start();
            this.consoles = new EngineConsoles(this.Editor, this.Game, TimeProvider.System);
            this.Source = new EnginePaletteSource(this.consoles, this.Variables.Object);
        }

        public FakeEngineCommands Editor { get; } = new();

        public FakeEngineCommands Game { get; } = new();

        public Mock<IEngineVariables> Variables { get; } = new();

        public EnginePaletteSource Source { get; }

        public void Dispose()
        {
            this.Source.Dispose();
            this.consoles.Dispose();
        }
    }
}
