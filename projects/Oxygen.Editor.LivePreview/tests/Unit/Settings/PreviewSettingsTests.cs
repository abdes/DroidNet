// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;
using AwesomeAssertions;
using Microsoft.EntityFrameworkCore;
using Moq;
using Oxygen.Editor.Data;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.LivePreview.Settings;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.Runtime.Testing;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.LivePreview.Tests.Settings;

/// <summary>Checks project preference persistence independently of the native rendering loop.</summary>
[TestClass]
internal sealed class PreviewSettingsTests
{
    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    public async Task PreferencesRoundTripThroughSqlite()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        _ = fixture.Engine.Object.TargetFps.Should().Be(0);
        fixture.Engine.Verify(value => value.SetVSyncEnabled(enabled: true), Times.Once());
        fixture.Engine.Verify(value => value.SetAlwaysRenderPanes(alwaysRender: false), Times.Once());
        _ = service.MaxFrameRateCap.Should().Be(1000);

        service.FrameRateCapEnabled = true;
        service.FrameRateCap = 45;
        service.VSyncEnabled = false;
        service.AlwaysRenderPanes = true;
        await service.FlushAsync().ConfigureAwait(false);
        _ = fixture.Engine.Object.TargetFps.Should().Be(45);
        fixture.Engine.Verify(value => value.SetVSyncEnabled(enabled: false), Times.Once());
        fixture.Engine.Verify(value => value.SetAlwaysRenderPanes(alwaysRender: true), Times.Once());

        using var reopened = fixture.CreateService();
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        _ = reopened.FrameRateCapEnabled.Should().BeTrue();
        _ = reopened.FrameRateCap.Should().Be(45);
        _ = reopened.VSyncEnabled.Should().BeFalse();
        _ = reopened.AlwaysRenderPanes.Should().BeTrue();
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>Turning the cap off uncaps the engine but keeps the chosen cap for later.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task DisablingTheCapUncapsTheEngineAndKeepsTheValue()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCapEnabled = true;
        service.FrameRateCap = 90;

        service.FrameRateCapEnabled = false;

        _ = fixture.Engine.Object.TargetFps.Should().Be(0);
        _ = service.FrameRateCap.Should().Be(90);
        service.FrameRateCapEnabled = true;
        _ = fixture.Engine.Object.TargetFps.Should().Be(90);
    }

    /// <summary>Preferences saved before vsync and the cap existed drop the old cap and logging threshold.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task EarlierPreferencesRestoreUncappedWithVSync()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var store = new EditorSettingsManager(fixture.Database);
        var context = SettingContext.Project(Path.TrimEndingDirectorySeparator(fixture.Project.ProjectRoot.FullPath).ToUpperInvariant());
        await store.SaveSettingAsync(
            new SettingKey<EarlierPreferences>("WorldEditor", "Preview"),
            new EarlierPreferences(fixture.Project.ProjectId, 60, 1),
            context,
            ct: this.TestContext.CancellationToken).ConfigureAwait(false);

        // A later session reads the stored row, not the writer's typed cache.
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);

        _ = service.FrameRateCapEnabled.Should().BeFalse();
        _ = service.VSyncEnabled.Should().BeTrue();
        _ = fixture.Engine.Object.TargetFps.Should().Be(0);
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>Each project's session restores the project's own preferences on the same running engine.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task SessionsOfTwoProjectsKeepTheirOwnPreferences()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCapEnabled = true;
        service.FrameRateCap = 30;
        await service.FlushAsync().ConfigureAwait(false);

        using var second = new TestSession(Fixture.ProjectAt("Second"));
        using var secondService = fixture.CreateService(session: second);
        await secondService.EnsureRestoredAsync().ConfigureAwait(false);
        _ = secondService.FrameRateCapEnabled.Should().BeFalse();
        _ = fixture.Engine.Object.TargetFps.Should().Be(0);
        secondService.FrameRateCap = 50;
        await secondService.FlushAsync().ConfigureAwait(false);

        using var firstAgain = fixture.CreateService();
        await firstAgain.EnsureRestoredAsync().ConfigureAwait(false);
        _ = firstAgain.FrameRateCap.Should().Be(30);
        _ = fixture.Engine.Object.TargetFps.Should().Be(30);
    }

    /// <summary>A new project at a previously used path cannot inherit the old project's preferences.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task ReusedPathRequiresMatchingProjectIdentity()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCapEnabled = true;
        service.FrameRateCap = 15;
        await service.FlushAsync().ConfigureAwait(false);
        using var replacement = new TestSession(Fixture.ProjectAt("First"));
        using var replaced = fixture.CreateService(session: replacement);
        await replaced.EnsureRestoredAsync().ConfigureAwait(false);
        _ = replaced.FrameRateCapEnabled.Should().BeFalse();
        _ = replaced.FrameRateCap.Should().Be(EngineConstants.DefaultFrameRateCap);
    }

    /// <summary>A late settings load does not change the engine once the session's lifetime ended.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task EndedSessionDoesNotApplyDelayedLoad()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var store = new Mock<IEditorSettingsManager>();
        var loaded = new TaskCompletionSource<PreviewSettingsService.Preferences?>(TaskCreationOptions.RunContinuationsAsynchronously);
        _ = store.Setup(value => value.LoadSettingAsync(PreviewSettingsService.Key, It.IsAny<SettingContext>(), It.IsAny<IProgress<SettingsProgress>>(), It.IsAny<CancellationToken>())).Returns(loaded.Task);
        using var service = fixture.CreateService(store.Object);
        var restoration = service.EnsureRestoredAsync();
        fixture.Session.End();
        loaded.SetResult(new() { ProjectId = fixture.Project.ProjectId, FrameRateCapEnabled = true, FrameRateCap = 15 });
        await restoration.ConfigureAwait(false);
        fixture.Engine.VerifySet(value => value.TargetFps = It.IsAny<uint>(), Times.Never());
        fixture.Engine.Verify(value => value.SetVSyncEnabled(It.IsAny<bool>()), Times.Never());
    }

    /// <summary>Persistence failure leaves the accepted live value and publishes the actual storage error.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task SaveFailureRemainsVisibleAndDoesNotPoisonLaterWrites()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var store = new Mock<IEditorSettingsManager>();
        _ = store.Setup(value => value.SaveSettingAsync(PreviewSettingsService.Key, It.IsAny<PreviewSettingsService.Preferences>(), It.IsAny<SettingContext>(), It.IsAny<IProgress<SettingsProgress>>(), It.IsAny<CancellationToken>()))
            .ThrowsAsync(new IOException("Preferences database is unavailable."));
        using var service = fixture.CreateService(store.Object);
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCapEnabled = true;
        await service.FlushAsync().ConfigureAwait(false);
        _ = fixture.Engine.Object.TargetFps.Should().Be((uint)EngineConstants.DefaultFrameRateCap);
        _ = fixture.Results.Should().ContainSingle().Which.Diagnostics.Should()
            .ContainSingle(issue => issue.Code == DiagnosticCodes.SettingsPrefix + "SAVE_FAILED");

        _ = store.Setup(value => value.SaveSettingAsync(PreviewSettingsService.Key, It.IsAny<PreviewSettingsService.Preferences>(), It.IsAny<SettingContext>(), It.IsAny<IProgress<SettingsProgress>>(), It.IsAny<CancellationToken>())).Returns(Task.CompletedTask);
        service.FrameRateCap = 50;
        await service.FlushAsync().ConfigureAwait(false);
        _ = fixture.Engine.Object.TargetFps.Should().Be(50);
        _ = fixture.Results.Should().ContainSingle();
    }

    /// <summary>Closing waits for rapid toolbar changes to reach persistent storage in order.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task FlushPreservesTheLastAcceptedEdit()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        for (var fps = 20; fps <= 40; ++fps)
        {
            service.FrameRateCap = fps;
        }

        await service.FlushAsync().ConfigureAwait(false);
        using var reopened = fixture.CreateService();
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        _ = reopened.FrameRateCap.Should().Be(40);
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>A slow store receives only the in-flight value and the latest value from a slider drag.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task SlowStoreCoalescesSliderChanges()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var store = new Mock<IEditorSettingsManager>();
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var writes = new List<int>();
        _ = store.Setup(value => value.SaveSettingAsync(PreviewSettingsService.Key, It.IsAny<PreviewSettingsService.Preferences>(), It.IsAny<SettingContext>(), It.IsAny<IProgress<SettingsProgress>>(), It.IsAny<CancellationToken>()))
            .Callback<SettingKey<PreviewSettingsService.Preferences>, PreviewSettingsService.Preferences, SettingContext?, IProgress<SettingsProgress>?, CancellationToken>(
                (_, value, _, _, _) => writes.Add(value.FrameRateCap))
            .Returns(() => writes.Count == 1 ? release.Task : Task.CompletedTask);
        using var service = fixture.CreateService(store.Object);
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        for (var fps = 20; fps <= 50; ++fps)
        {
            service.FrameRateCap = fps;
        }

        _ = writes.Should().Equal(20);
        var closing = service.FlushAsync();
        _ = closing.IsCompleted.Should().BeFalse();
        release.SetResult();
        await closing.ConfigureAwait(false);
        _ = writes.Should().Equal(20, 50);
        service.FrameRateCap = 50;
        await service.FlushAsync().ConfigureAwait(false);
        _ = writes.Should().HaveCount(2);
    }

    /// <summary>Windows path casing and trailing separators do not change the preference identity.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task EquivalentProjectPathsRestoreTheSamePreferences()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCap = 45;
        await service.FlushAsync().ConfigureAwait(false);
        using var sameProject = new TestSession(fixture.Project with
        {
            ProjectRoot = FileSystemPath.From(fixture.Project.ProjectRoot.FullPath.ToUpperInvariant() + Path.DirectorySeparatorChar),
        });
        using var reopened = fixture.CreateService(session: sameProject);
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        _ = reopened.FrameRateCap.Should().Be(45);
    }

    /// <summary>
    ///     The ground grid starts at the engine defaults, every edit reaches the engine, and the grid is the user's:
    ///     another project restores it too.
    /// </summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task GroundGridIsSavedForTheUserAcrossProjects()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        fixture.Engine.Verify(value => value.SetGroundGrid(new GroundGridSettings()), Times.Once());

        service.GroundGrid.Spacing = 2.5f;
        service.GroundGrid.MajorEvery = 4;
        service.GroundGrid.SmoothMotion = false;
        service.GroundGrid.MinorColor = Windows.UI.Color.FromArgb(255, 255, 0, 0);
        await service.FlushAsync().ConfigureAwait(false);
        var edited = new GroundGridSettings
        {
            Spacing = 2.5f,
            MajorEvery = 4,
            SmoothMotion = false,
            MinorColor = new(1f, 0f, 0f, 1f),
        };
        fixture.Engine.Verify(value => value.SetGroundGrid(edited), Times.Once());

        using var second = new TestSession(Fixture.ProjectAt("Second"));
        using var reopened = fixture.CreateService(session: second);
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        _ = reopened.GroundGrid.Spacing.Should().Be(2.5f);
        _ = reopened.GroundGrid.MajorEvery.Should().Be(4);
        _ = reopened.GroundGrid.SmoothMotion.Should().BeFalse();
        _ = reopened.GroundGrid.MinorColor.Should().Be(Windows.UI.Color.FromArgb(255, 255, 0, 0));
        fixture.Engine.Verify(value => value.SetGroundGrid(edited), Times.Exactly(2));

        reopened.GroundGrid.ResetToDefaultsCommand.Execute(parameter: null);
        _ = reopened.GroundGrid.Spacing.Should().Be(1f);
        fixture.Engine.Verify(value => value.SetGroundGrid(new GroundGridSettings()), Times.Exactly(2));
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>An edit outside the engine's range is clamped; one that is not a number keeps the current value.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task GroundGridEditsAreClampedToTheEngineRanges()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);

        service.GroundGrid.Spacing = -3f;
        service.GroundGrid.MajorEvery = 0;
        service.GroundGrid.LineThickness = -0.5f;
        service.GroundGrid.SmoothTime = 0f;
        service.GroundGrid.FadePower = float.NaN;

        _ = service.GroundGrid.Spacing.Should().Be(GroundGridRanges.MinSpacing);
        _ = service.GroundGrid.MajorEvery.Should().Be(1);
        _ = service.GroundGrid.LineThickness.Should().Be(0f);
        _ = service.GroundGrid.SmoothTime.Should().Be(GroundGridRanges.MinSmoothTime);
        _ = service.GroundGrid.FadePower.Should().Be(2f);
    }

    /// <summary>A stored grid value outside its range restores its default; the valid ones are kept.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task UnusableStoredGroundGridValuesRestoreDefaults()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var store = new EditorSettingsManager(fixture.Database);
        await store.SaveSettingAsync(
            PreviewSettingsService.GroundGridKey,
            new GroundGridSettings { Spacing = -1f, MajorEvery = 0, HorizonBoost = 0.8f, AxisColorX = new(2f, 0f, 0f, 1f) },
            SettingContext.Application(),
            ct: this.TestContext.CancellationToken).ConfigureAwait(false);

        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);

        var restored = new GroundGridSettings { HorizonBoost = 0.8f };
        fixture.Engine.Verify(value => value.SetGroundGrid(restored), Times.Once());
        _ = service.GroundGrid.Spacing.Should().Be(1f);
        _ = service.GroundGrid.HorizonBoost.Should().Be(0.8f);
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>
    ///     A color picker showing the stored color as 8-bit channels writes it back unchanged, which keeps the precise
    ///     stored channels and saves nothing.
    /// </summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task UnchangedPickerColorKeepsTheStoredChannels()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);

        service.GroundGrid.MinorColor = service.GroundGrid.MinorColor;
        await service.FlushAsync().ConfigureAwait(false);

        fixture.Engine.Verify(value => value.SetGroundGrid(It.IsAny<GroundGridSettings>()), Times.Once());
        using var reopened = fixture.CreateService();
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        fixture.Engine.Verify(value => value.SetGroundGrid(new GroundGridSettings()), Times.Exactly(2));
    }

    /// <summary>An engine that does not run takes no preference; it takes the accepted ones when it starts running.</summary>
    /// <param name="state">The state in which the engine does not run yet.</param>
    /// <returns>The verification task.</returns>
    [TestMethod]
    [DataRow(EngineServiceState.NoEngine)]
    [DataRow(EngineServiceState.Ready)]
    [DataRow(EngineServiceState.Starting)]
    public async Task PreferencesWaitForARunningEngine(EngineServiceState state)
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        fixture.EngineState = state;
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.FrameRateCapEnabled = true;
        service.FrameRateCap = 45;
        service.GroundGrid.Spacing = 2f;
        await service.FlushAsync().ConfigureAwait(false);

        fixture.Engine.VerifySet(value => value.TargetFps = It.IsAny<uint>(), Times.Never());
        fixture.Engine.Verify(value => value.SetVSyncEnabled(It.IsAny<bool>()), Times.Never());
        fixture.Engine.Verify(value => value.SetGroundGrid(It.IsAny<GroundGridSettings>()), Times.Never());
        _ = fixture.Results.Should().BeEmpty("an engine that does not run rejects nothing");

        fixture.ChangeState(EngineServiceState.Running);

        _ = fixture.Engine.Object.TargetFps.Should().Be(45);
        fixture.Engine.Verify(value => value.SetVSyncEnabled(enabled: true), Times.Once());
        fixture.Engine.Verify(value => value.SetGroundGrid(new GroundGridSettings { Spacing = 2f }), Times.Once());
    }

    /// <summary>An engine that starts running while the preferences are read takes them, within its own limits.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task EngineThatStartsDuringTheRestorationTakesThePreferences()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        fixture.EngineState = EngineServiceState.Starting;
        var store = new Mock<IEditorSettingsManager>();
        var loaded = new TaskCompletionSource<PreviewSettingsService.Preferences?>(TaskCreationOptions.RunContinuationsAsynchronously);
        _ = store.Setup(value => value.LoadSettingAsync(PreviewSettingsService.Key, It.IsAny<SettingContext>(), It.IsAny<IProgress<SettingsProgress>>(), It.IsAny<CancellationToken>())).Returns(loaded.Task);
        using var service = fixture.CreateService(store.Object);
        var restoration = service.EnsureRestoredAsync();

        fixture.ChangeState(EngineServiceState.Running);
        loaded.SetResult(new() { ProjectId = fixture.Project.ProjectId, FrameRateCapEnabled = true, FrameRateCap = 45 });
        await restoration.ConfigureAwait(false);

        _ = fixture.Engine.Object.TargetFps.Should().Be(45);
        _ = service.MaxFrameRateCap.Should().Be(1000);
    }

    /// <summary>An engine that stops and starts again takes the accepted preferences again.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task RestartedEngineTakesThePreferencesAgain()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        using var service = fixture.CreateService();
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        service.VSyncEnabled = false;
        fixture.ChangeState(EngineServiceState.NoEngine);
        fixture.Engine.Invocations.Clear();

        fixture.ChangeState(EngineServiceState.Running);

        fixture.Engine.Verify(value => value.SetVSyncEnabled(enabled: false), Times.Once());
        fixture.Engine.Verify(value => value.SetGroundGrid(It.IsAny<GroundGridSettings>()), Times.Once());
        _ = fixture.Results.Should().BeEmpty();
    }

    /// <summary>Vsync and the frame rate that a command has set are the project's settings from then on.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task VariableSetByACommand_IsKeptAsTheSetting()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var commands = new FakeEngineCommands();
        commands.AddVariable("gfx.vsync", "Wait for the display", JsonValue.Create(value: true), JsonValue.Create(value: true));
        commands.AddVariable("ngin.target_fps", "How many frames", JsonValue.Create(0), JsonValue.Create(0));
        commands.Start();
        using var consoles = new EngineConsoles(commands, new FakeEngineCommands(), System.TimeProvider.System);
        using var service = fixture.CreateService(variables: consoles.Editor.Catalog);
        await service.EnsureRestoredAsync().ConfigureAwait(false);

        commands.SetFromElsewhere("gfx.vsync", JsonValue.Create(value: false));
        commands.SetFromElsewhere("ngin.target_fps", JsonValue.Create(45));
        _ = service.VSyncEnabled.Should().BeFalse();
        _ = service.FrameRateCapEnabled.Should().BeTrue();
        _ = service.FrameRateCap.Should().Be(45);

        commands.SetFromElsewhere("ngin.target_fps", JsonValue.Create(0));
        _ = service.FrameRateCapEnabled.Should().BeFalse();
        _ = service.FrameRateCap.Should().Be(45, "the cap is there when it is switched on again");
        _ = consoles.ChangedIn(EngineTarget.Editor).Should().BeEmpty();

        await service.FlushAsync().ConfigureAwait(false);
        using var reopened = fixture.CreateService();
        await reopened.EnsureRestoredAsync().ConfigureAwait(false);
        _ = reopened.VSyncEnabled.Should().BeFalse();
    }

    /// <summary>A setting that is switched in the viewport reaches the engine without a command, so its variable is read again.</summary>
    /// <returns>The verification task.</returns>
    [TestMethod]
    public async Task SettingSwitched_ReadsItsVariableAgain()
    {
        var fixture = await Fixture.CreateAsync().ConfigureAwait(false);
        await using var lifetime = fixture.ConfigureAwait(false);
        var commands = new FakeEngineCommands();
        commands.AddVariable("gfx.vsync", "Wait for the display", JsonValue.Create(value: true), JsonValue.Create(value: true));
        commands.Start();
        using var consoles = new EngineConsoles(commands, new FakeEngineCommands(), System.TimeProvider.System);
        using var service = fixture.CreateService(variables: consoles.Editor.Catalog);
        await service.EnsureRestoredAsync().ConfigureAwait(false);
        _ = fixture.Engine.Setup(value => value.SetVSyncEnabled(enabled: false))
            .Callback(() => commands.StartWith("gfx.vsync", JsonValue.Create(value: false)));

        service.VSyncEnabled = false;

        _ = consoles.Editor.Catalog.Variables["gfx.vsync"].Value.Should().Be("false");
    }

    /// <summary>The stored shape before vsync, the frame-rate cap and pane rendering were preferences.</summary>
    private sealed record EarlierPreferences(Guid ProjectId, int TargetFps, int LoggingVerbosity);

    private sealed class Fixture : IAsyncDisposable
    {
        private readonly Mock<IOperationResultPublisher> publisher = new();

        public Mock<IEngineService> Engine { get; } = new();

        /// <summary>Gets or sets the engine's state; it runs unless a test stops it.</summary>
        public EngineServiceState EngineState { get; set; } = EngineServiceState.Running;

        public PersistentState Database { get; } = new(new DbContextOptionsBuilder<PersistentState>().UseSqlite("Data Source=:memory:").Options);

        public TestSession Session { get; } = new(ProjectAt("First"));

        public ProjectContext Project => this.Session.Context;

        public List<OperationResult> Results { get; } = [];

        public static async Task<Fixture> CreateAsync()
        {
            var fixture = new Fixture();
            await fixture.Database.Database.OpenConnectionAsync(fixture.Session.Lifetime).ConfigureAwait(false);
            _ = await fixture.Database.Database.EnsureCreatedAsync(fixture.Session.Lifetime).ConfigureAwait(false);
            _ = fixture.Engine.SetupProperty(value => value.TargetFps, 0u);
            _ = fixture.Engine.SetupGet(value => value.MaxTargetFps).Returns(1000);
            _ = fixture.Engine.SetupGet(value => value.State).Returns(() => fixture.EngineState);
            _ = fixture.publisher.Setup(value => value.Publish(It.IsAny<OperationResult>())).Callback<OperationResult>(fixture.Results.Add);
            return fixture;
        }

        public static ProjectContext ProjectAt(string name)
            => TestProject.Create(new MockFileSystem(), Path.Combine(Path.GetTempPath(), "Oxygen.PreviewPreferences", name)).Context with { Name = name };

        public PreviewSettingsService CreateService(IEditorSettingsManager? store = null, TestSession? session = null, EngineCatalog? variables = null)
            => new(this.Engine.Object, store ?? new EditorSettingsManager(this.Database), session ?? this.Session, this.publisher.Object, new OperationStatusReducer(), variables: variables);

        /// <summary>Moves the engine to another state, as the engine service reports it.</summary>
        /// <param name="state">The new state.</param>
        public void ChangeState(EngineServiceState state)
        {
            var previous = this.EngineState;
            this.EngineState = state;
            this.Engine.Raise(value => value.StateChanged += null, this.Engine.Object, new EngineStateChangedEventArgs(Guid.NewGuid(), previous, state));
        }

        public ValueTask DisposeAsync()
        {
            this.Session.Dispose();
            return this.Database.DisposeAsync();
        }
    }
}
