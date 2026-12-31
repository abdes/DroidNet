// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.Console.Variables;
using Oxygen.Editor.Controls.PropertyEditors;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.Runtime.Testing;

namespace Oxygen.Editor.Console.Unit.Tests;

/// <summary>The dialog shows what the engine has told of its variables, finds them, changes them and puts them back.</summary>
[TestClass]
public sealed class EngineVariablesViewModelTests
{
    private const string Contact = "vtx.shadows.contact.enable";
    private const string Distance = "vtx.fog.distance";
    private const string VSync = "gfx.vsync";
    private const string Gravity = "phys.gravity";

    /// <summary>A search leaves the variables whose name or help has it, with the sections open; without it, each section is as it was.</summary>
    [TestMethod]
    public void Search_LeavesWhatMatchesAndOpensItsSections()
    {
        using var fixture = new Fixture();
        _ = fixture.Domains.Should().Equal("vtx", "gfx", "phys");

        fixture.Dialog.Search = "SHADOW";
        _ = fixture.Shown.Should().Equal(Contact);

        fixture.Dialog.Search = "falls";
        _ = fixture.Shown.Should().Equal([Gravity], "the help says what falls");
        _ = fixture.Dialog.Sections.Should().ContainSingle().Which.IsExpanded.Should().BeTrue();

        fixture.Dialog.Search = string.Empty;
        _ = fixture.Section("phys").IsExpanded.Should().BeFalse("nobody has opened it");
    }

    /// <summary>A section that the author has opened is open again after a search.</summary>
    [TestMethod]
    public void Section_OpenedByTheAuthor_IsOpenAfterASearch()
    {
        using var fixture = new Fixture();
        fixture.Section("phys").IsExpanded = true;
        fixture.Section("vtx").IsExpanded = false;

        fixture.Dialog.Search = "e";
        fixture.Dialog.Search = string.Empty;

        _ = fixture.Section("phys").IsExpanded.Should().BeTrue();
        _ = fixture.Section("vtx").IsExpanded.Should().BeFalse();
    }

    /// <summary>The variables whose names share the parts between the domain and the last one are a group, with these as its heading.</summary>
    [TestMethod]
    public void Groups_HaveTheMiddleOfTheNameAsHeading()
    {
        using var fixture = new Fixture();

        var groups = fixture.Section("vtx").Groups;

        _ = groups.Select(static group => group.Heading).Should().Equal("Fog", "Shadows · Contact");
        _ = groups[1].Cards.Should().Equal(fixture.Card(Contact));
        _ = fixture.Card(Contact).Label.Should().Be("Enable");
    }

    /// <summary>A changed variable has the mark and is among the changed ones; its reset gives it the engine's default.</summary>
    [TestMethod]
    public void SwitchAndReset_ChangeTheEngineAndTheMark()
    {
        using var fixture = new Fixture();
        var card = fixture.Card(Contact);

        card.IsOn = false;
        _ = fixture.Sets.Should().Equal((Contact, "false"));
        _ = card.OverrideState.Should().Be(OverrideState.Full);
        _ = card.ResetToolTip.Should().Be("Reset to on");
        _ = fixture.Dialog.OnlyChangedToolTip.Should().Be("Show only the changed variables (1)");
        _ = fixture.Section("vtx").ChangedText.Should().Be("1 changed");

        card.ResetCommand.Execute(parameter: null);
        _ = fixture.Sets.Should().Equal((Contact, "false"), (Contact, "true"));
        _ = card.OverrideState.Should().Be(OverrideState.None);
        _ = fixture.Dialog.HasChanges.Should().BeFalse();
    }

    /// <summary>What the card shows is what the engine has, also when it has brought the number back into its limits.</summary>
    [TestMethod]
    public void Number_OutsideTheLimits_ShowsWhatTheEngineTook()
    {
        using var fixture = new Fixture();
        var card = fixture.Card(Distance);

        card.Number = 5000;

        _ = card.Number.Should().Be(1000);
        _ = card.HasError.Should().BeFalse();
    }

    /// <summary>A value that the engine refuses goes back, with the engine's own words, until it takes one.</summary>
    [TestMethod]
    public void Value_Refused_GoesBackWithTheEnginesError()
    {
        using var fixture = new Fixture();
        var card = fixture.Card(Distance);
        fixture.Editor.OnSet = static (_, _) => Task.FromResult(new EngineAnswer(Result: null, new EngineError(-32000, "not today", Data: null)));

        card.Number = 30;
        _ = card.Error.Should().Be("not today");
        _ = card.Number.Should().Be(20);

        fixture.Editor.OnSet = fixture.Editor.SetAsync;
        card.Number = 30;
        _ = card.HasError.Should().BeFalse();
        _ = card.Number.Should().Be(30);
    }

    /// <summary>While a value is on its way, only the last of those that follow is sent after it, and no old one shows.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task Number_ChangedWhileOneIsSent_SendsOnlyTheLast()
    {
        using var fixture = new Fixture();
        var card = fixture.Card(Distance);
        var first = new TaskCompletionSource<EngineAnswer>(TaskCreationOptions.RunContinuationsAsynchronously);
        var sent = new List<string>();
        fixture.Editor.OnSet = (name, value) =>
        {
            sent.Add(value);
            return sent.Count == 1 ? first.Task : fixture.Editor.SetAsync(name, value);
        };
        var settled = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        card.Number = 21;
        card.Number = 22;
        card.Number = 23;
        _ = card.Number.Should().Be(23);
        card.PropertyChanged += (_, _) =>
        {
            if (fixture.IsKnown(Distance, "23"))
            {
                _ = settled.TrySetResult();
            }
        };
        first.SetResult(await fixture.Editor.SetAsync(Distance, "21").ConfigureAwait(false));
        await settled.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        _ = sent.Should().Equal("21", "23");
        _ = card.Number.Should().Be(23);
    }

    /// <summary>A value that a program has started with is nobody's change.</summary>
    [TestMethod]
    public void ValueOfTheProgram_IsNoChange()
    {
        using var fixture = new Fixture(static engine => engine.StartWith(Contact, JsonValue.Create(value: false)));

        _ = fixture.Card(Contact).IsOn.Should().BeFalse();
        _ = fixture.Card(Contact).OverrideState.Should().Be(OverrideState.None);
        _ = fixture.Dialog.HasChanges.Should().BeFalse();
    }

    /// <summary>Only the changed ones show when that is asked for, and when none is left, the dialog says so and leads back.</summary>
    [TestMethod]
    public void OnlyChanged_LastOneReset_SaysThatAllHaveTheirDefaults()
    {
        using var fixture = new Fixture();
        fixture.Card(Contact).IsOn = false;

        fixture.Dialog.ShowChangedOfEditor();
        _ = fixture.Shown.Should().Equal(Contact);

        fixture.Card(Contact).ResetCommand.Execute(parameter: null);
        _ = fixture.Shown.Should().BeEmpty();
        _ = fixture.Dialog.Notice!.Title.Should().Be("Every variable has its default.");

        fixture.Dialog.Notice.Action!.Execute(parameter: null);
        _ = fixture.Shown.Should().HaveCount(4);
    }

    /// <summary>Reset all gives each changed variable its default once, those that a search hides too, and leaves the other engine alone.</summary>
    /// <returns>A task that represents the test.</returns>
    [TestMethod]
    public async Task ResetAll_ResetsEachChangedVariableOfTheTargetOnce()
    {
        using var fixture = new Fixture();
        fixture.Game.AddVariable(Gravity, "How things fall", JsonValue.Create(1), JsonValue.Create(9));
        fixture.Card(Contact).IsOn = false;
        fixture.Card(Distance).Number = 30;
        fixture.Game.Start();
        fixture.Consoles.Target = EngineTarget.Editor;
        fixture.Dialog.Search = "fog";
        var before = fixture.Sets.Count;
        _ = fixture.Dialog.ResetQuestion.Should().Be("Reset 2 variables of the editor's engine to their defaults?");

        await fixture.Dialog.ResetAllCommand.ExecuteAsync(parameter: null).ConfigureAwait(false);

        _ = fixture.Sets.Skip(before).Should().Equal((Distance, "20"), (Contact, "true"));
        _ = fixture.Dialog.HasChanges.Should().BeFalse();
        _ = SetsOf(fixture.Game).Should().BeEmpty();
    }

    /// <summary>The dialog shows the engine that is the target, and its changes go there.</summary>
    [TestMethod]
    public void Target_TurnsToTheGame_ShowsAndChangesTheGame()
    {
        using var fixture = new Fixture();
        fixture.Game.AddVariable(Gravity, "How things fall", JsonValue.Create(9), JsonValue.Create(9));

        fixture.Game.Start();
        _ = fixture.Shown.Should().Equal(Gravity);
        fixture.Card(Gravity).Number = 3;

        _ = SetsOf(fixture.Game).Should().Equal((Gravity, "3"));
        _ = fixture.Sets.Should().BeEmpty();
    }

    /// <summary>Without the editor's engine, the dialog says so and starts it; its variables are there when it is.</summary>
    [TestMethod]
    public void EngineStopped_OffersToStartIt()
    {
        using var fixture = new Fixture();

        fixture.Editor.End();
        _ = fixture.Shown.Should().BeEmpty();
        fixture.Dialog.Notice!.Action!.Execute(parameter: null);

        _ = fixture.Starts.Should().Be(1);
        _ = fixture.Shown.Should().HaveCount(4);
        _ = fixture.Dialog.HasNotice.Should().BeFalse();
    }

    /// <summary>A variable that the editor has never heard of shows with all that the engine tells of it.</summary>
    [TestMethod]
    public void UnknownVariable_ShowsWhatTheEngineTells()
    {
        using var fixture = new Fixture(static engine =>
        {
            engine.AddVariable("moon.dust.grain_size", "How fine the dust is", JsonValue.Create(0.00025), JsonValue.Create(0.00025));
            engine.Limit("moon.dust.grain_size", 0, 1);
            engine.Measure("moon.dust.grain_size", "parsec");
            engine.Mark("moon.dust.grain_size", "RequiresRestart");
        });

        var section = fixture.Dialog.Sections[^1];
        var card = fixture.Card("moon.dust.grain_size");
        _ = section.Domain.Title.Should().Be("moon");
        _ = section.Domain.Guide.Should().BeEmpty();
        _ = card.Label.Should().Be("Grain size");
        _ = card.Unit!.Abbreviation.Should().Be("parsec");
        _ = card.Mask.Should().Be("~.#####", "a small default must not show as nothing");
        _ = card.Maximum.Should().Be(1);
        _ = card.Description.Should().Contain("How fine the dust is").And.Contain("moon.dust.grain_size").And.Contain("0 to 1").And.Contain("restart").And.Contain("Not kept");
    }

    /// <summary>A name without a domain is its own section, and has no heading.</summary>
    [TestMethod]
    public void NameWithoutADomain_IsASectionOfItsOwn()
    {
        using var fixture = new Fixture(static engine => engine.AddVariable("speed", "How fast", JsonValue.Create(1), JsonValue.Create(1)));

        _ = fixture.Section("speed").Groups.Should().ContainSingle().Which.Heading.Should().BeEmpty();
        _ = fixture.Card("speed").Label.Should().Be("Speed");
    }

    /// <summary>The unit of a variable is one of the editor's own.</summary>
    [TestMethod]
    public void KnownUnit_IsThatOfTheInspectors()
    {
        using var fixture = new Fixture(static engine => engine.Measure(Distance, "metre"));

        _ = fixture.Card(Distance).Unit!.Abbreviation.Should().Be("m");
        _ = fixture.Card(Distance).ResetToolTip.Should().Be("Reset to 20 m");
    }

    /// <summary>All of it is known before the dialog opens: opening it again asks the engine nothing.</summary>
    [TestMethod]
    public void OpenAgain_AsksTheEngineNothing()
    {
        using var fixture = new Fixture();
        var asked = fixture.Editor.Requests.Count;

        using var second = new EngineVariablesViewModel(fixture.Consoles, static () => Task.CompletedTask, fixture.States);

        _ = second.Sections.Should().HaveCount(3);
        _ = fixture.Editor.Requests.Should().HaveCount(asked);
    }

    /// <summary>The sections and the filter for the changed ones are as the user left them; a search ends with the window.</summary>
    [TestMethod]
    public async Task OpenAgain_IsAsTheUserLeftIt()
    {
        using var fixture = new Fixture();
        fixture.Section("vtx").IsExpanded = false;
        fixture.Section("gfx").IsExpanded = true;
        fixture.Dialog.Search = "fog";
        fixture.Dialog.OnlyChanged = true;

        using var second = new EngineVariablesViewModel(fixture.Consoles, static () => Task.CompletedTask, fixture.States);
        await second.Loading.ConfigureAwait(false);

        _ = second.OnlyChanged.Should().BeTrue();
        _ = second.Search.Should().BeEmpty();
        second.OnlyChanged = false;
        _ = second.Sections.Where(static section => section.IsExpanded).Select(static section => section.Domain.Id).Should().Equal("gfx");
    }

    private static IEnumerable<(string Name, string Value)> SetsOf(FakeEngineCommands engine)
        => engine.Requests
            .Where(static request => string.Equals(request.Name, "cvar.set", StringComparison.Ordinal))
            .Select(static request => (request.Arguments["name"]!.GetValue<string>(), request.Arguments["value"]!.GetValue<string>()));

    private sealed class Fixture : IDisposable
    {
        public Fixture(Action<FakeEngineCommands>? prepare = null)
        {
            this.Editor.AddVariable(Contact, "Draw contact shadows", JsonValue.Create(value: true), JsonValue.Create(value: true));
            this.Editor.AddVariable(Distance, "Where the haze begins", JsonValue.Create(20), JsonValue.Create(20));
            this.Editor.Limit(Distance, 1, 1000);
            this.Editor.AddVariable(VSync, "Wait for the display", JsonValue.Create(value: true), JsonValue.Create(value: true));
            this.Editor.AddVariable(Gravity, "How fast something falls", JsonValue.Create(9), JsonValue.Create(9));
            prepare?.Invoke(this.Editor);
            this.Editor.Start();
            this.Consoles = new EngineConsoles(this.Editor, this.Game, TimeProvider.System);
            this.Dialog = new EngineVariablesViewModel(
                this.Consoles,
                () =>
                {
                    this.Starts++;
                    this.Editor.Start();
                    return Task.CompletedTask;
                },
                this.States);
        }

        public FakeEngineCommands Editor { get; } = new();

        public FakeEngineCommands Game { get; } = new();

        public EngineConsoles Consoles { get; }

        public KeptStates States { get; } = new(new InMemoryEditorSettings());

        public EngineVariablesViewModel Dialog { get; }

        public int Starts { get; private set; }

        public IReadOnlyList<(string Name, string Value)> Sets => [.. SetsOf(this.Editor)];

        public IEnumerable<string> Domains => this.Dialog.Sections.Select(static section => section.Domain.Id);

        public IEnumerable<string> Shown => this.Cards.Select(static card => card.Variable.Name);

        private IEnumerable<EngineVariableCard> Cards => this.Dialog.Sections.SelectMany(static section => section.Groups).SelectMany(static group => group.Cards);

        public EngineVariableSection Section(string domain)
            => this.Dialog.Sections.Single(section => string.Equals(section.Domain.Id, domain, StringComparison.Ordinal));

        public EngineVariableCard Card(string variable)
            => this.Cards.Single(card => string.Equals(card.Variable.Name, variable, StringComparison.Ordinal));

        public bool IsKnown(string variable, string value)
            => string.Equals(this.Consoles.Editor.Catalog.Variables[variable].Value, value, StringComparison.Ordinal);

        public void Dispose()
        {
            this.Dialog.Dispose();
            this.Consoles.Dispose();
        }
    }
}
