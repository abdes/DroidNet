// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using System.Reactive.Concurrency;
using System.Reactive.Subjects;
using AwesomeAssertions;
using DroidNet.Aura.Windowing;
using DroidNet.Hosting.WinUI;
using DroidNet.Tests;
using Microsoft.UI;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Editor.Scenes.Testing;
using Oxygen.Editor.Services;
using Oxygen.Editor.Shell.Windows;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.Composition.UI.Tests;

/// <summary>A window opens where the last one of its kind was: that of the same project, or that of the user.</summary>
/// <remarks>No window opens in these tests. They run on the UI thread, because a position is read and kept there.</remarks>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory("Window placement")]
public sealed class WindowPlacementServiceTests : VisualUserInterfaceTests
{
    [TestMethod]
    public Task Open_WorkspaceOfAProject_IsWhereThatOfTheSameProjectWas() => EnqueueAsync(async () =>
    {
        using var editor = new Editor();
        using var first = new TestSession(TestProject.Create(new MockFileSystem(), @"C:\First").Context);
        using var second = new TestSession(TestProject.Create(new MockFileSystem(), @"C:\Second").Context);
        await editor.OpenAndCloseAsync(EditorWindows.Workspace, first, "left").ConfigureAwait(true);
        await editor.OpenAndCloseAsync(EditorWindows.Workspace, second, "right").ConfigureAwait(true);

        _ = editor.Open(EditorWindows.Workspace, first).Should().Be("left");
        _ = editor.Open(EditorWindows.Workspace, second).Should().Be("right");
    });

    [TestMethod]
    public Task Open_WorkspaceOfACopiedProject_IsNotWhereThatOfTheOtherWas() => EnqueueAsync(async () =>
    {
        // Another project in the same folder has the same settings, and another identity.
        using var editor = new Editor();
        using var original = new TestSession(TestProject.Create(new MockFileSystem()).Context);
        using var other = new TestSession(TestProject.Create(new MockFileSystem()).Context);
        await editor.OpenAndCloseAsync(EditorWindows.Workspace, original, "left").ConfigureAwait(true);

        _ = editor.Open(EditorWindows.Workspace, other).Should().BeNull();
    });

    [TestMethod]
    public Task Open_Start_IsWhereTheUserLeftItWhateverProjectIsOpen() => EnqueueAsync(async () =>
    {
        using var editor = new Editor();
        using var project = new TestSession(TestProject.Create(new MockFileSystem()).Context);
        await editor.OpenAndCloseAsync(EditorWindows.Start, session: null, "corner").ConfigureAwait(true);

        _ = editor.Open(EditorWindows.Start, project).Should().Be("corner");
        _ = editor.Open(EditorWindows.Workspace, project).Should().BeNull();
    });

    [TestMethod]
    public Task Open_DocumentWindow_StaysWhereItsTabWasDropped() => EnqueueAsync(async () =>
    {
        using var editor = new Editor();
        using var project = new TestSession(TestProject.Create(new MockFileSystem()).Context);

        await editor.OpenAndCloseAsync(EditorWindows.Document, project, "dropped").ConfigureAwait(true);

        _ = editor.Open(EditorWindows.Document, project).Should().BeNull();
    });

    [TestMethod]
    public Task Close_FinalizedOffTheUiThread_ReadsThePositionOnTheUiThread() => EnqueueAsync(async () =>
    {
        using var editor = new Editor();

        // Aura may end a close on a thread of the pool, and a window belongs to the UI thread.
        await editor.OpenAndCloseAsync(EditorWindows.Start, session: null, "corner").ConfigureAwait(true);

        _ = editor.ReadOnUiThread.Should().BeTrue();
    });

    // The service over a window manager without windows, and settings in memory.
    private sealed class Editor : IDisposable
    {
        private readonly Mock<IWindowManagerService> windows = new();
        private readonly Mock<IProjectSessionHost> sessions = new();
        private readonly Subject<WindowLifecycleEvent> events = new();
        private readonly WindowPlacementService service;
        private readonly Dictionary<WindowId, string> restored = [];
        private string placement = string.Empty;
        private ulong lastWindow;

        public Editor()
        {
            _ = this.windows.SetupGet(static value => value.WindowEvents).Returns(this.events);
            _ = this.windows.Setup(static value => value.RestoreWindowPlacementAsync(It.IsAny<WindowId>(), It.IsAny<string>()))
                .Callback((WindowId window, string place) => this.restored[window] = place)
                .Returns(Task.CompletedTask);
            _ = this.windows.Setup(static value => value.GetWindowPlacementString(It.IsAny<WindowId>())).Returns(() =>
            {
                this.ReadOnUiThread = DispatcherQueue.GetForCurrentThread() is not null;
                return this.placement;
            });
            var dispatcher = DispatcherQueue.GetForCurrentThread();
            this.service = new WindowPlacementService(
                this.windows.Object,
                EditorWindows.Kinds,
                this.sessions.Object,
                new KeptStates(new InMemoryEditorSettings()),
                new HostingContext { Dispatcher = dispatcher, Application = Application.Current, DispatcherScheduler = new DispatcherQueueScheduler(dispatcher) });
        }

        public bool? ReadOnUiThread { get; private set; }

        public void Dispose()
        {
            this.service.Dispose();
            this.events.Dispose();
        }

        /// <summary>Opens a window.</summary>
        /// <returns>Where it was put, or <see langword="null"/> when it stayed where it was made.</returns>
        public string? Open(WindowKind kind, IProjectSession? session) => this.restored.GetValueOrDefault(this.Create(kind, session));

        public async Task OpenAndCloseAsync(WindowKind kind, IProjectSession? session, string place)
        {
            var window = this.Create(kind, session);
            this.placement = place;
            var step = await this.service.PrepareAsync(new WindowClose { Window = window, IsLastWindow = false }).ConfigureAwait(true);
            await Task.Run(step!.FinalizeAsync).ConfigureAwait(true);
        }

        // The settings in memory answer at once, so a window is in its place when this returns.
        private WindowId Create(WindowKind kind, IProjectSession? session)
        {
            var id = new WindowId(++this.lastWindow);
            _ = this.sessions.SetupGet(static value => value.Current).Returns(session);
            this.events.OnNext(WindowLifecycleEvent.Create(
                WindowLifecycleEventType.Created,
                Mock.Of<IManagedWindow>(window => window.Id == id && window.Category == kind.Category)));
            return id;
        }
    }
}
