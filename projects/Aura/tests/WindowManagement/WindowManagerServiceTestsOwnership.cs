// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Aura.Decoration;
using DroidNet.Aura.Settings;
using DroidNet.Aura.Windowing;
using DroidNet.Config;
using Microsoft.UI;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Moq;

namespace DroidNet.Aura.Tests;

/// <summary>
///     Windows that belong to another window: what <see cref="IWindowManagerService.RegisterOwnedWindowAsync"/> promises.
/// </summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory("UITest")]
public sealed class WindowManagerServiceTestsOwnership : WindowManagerServiceTestsBase
{
    private static readonly TimeSpan Limit = TimeSpan.FromSeconds(5);

    [TestMethod]
    public Task OwnedWindow_BelongsToItsOwnerAndHasNoPlaceInTheTaskbar_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);

        _ = owned.Owner.Should().Be(owner.Id);
        _ = owner.Owner.Should().BeNull();
        _ = owned.Window.AppWindow.OwnerWindowId.Should().Be(owner.Id);
        _ = owned.Window.AppWindow.IsShownInSwitchers.Should().BeFalse();

        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task RegisterOwnedWindowAsync_CentersTheWindowOverItsOwner_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var owner = await sut.RegisterWindowAsync(MakeSmallWindow("Owner")).ConfigureAwait(true);
        await sut.SetWindowBoundsAsync(owner.Id, new(200, 200, 600, 400)).ConfigureAwait(true);

        var owned = await sut.RegisterOwnedWindowAsync(MakeSmallWindow("Owned"), WindowCategory.Tool, owner.Id).ConfigureAwait(true);

        var (outer, inner) = (owner.CurrentBounds, owned.CurrentBounds);
        _ = (inner.X + (inner.Width / 2)).Should().BeCloseTo(outer.X + (outer.Width / 2), 1);
        _ = (inner.Y + (inner.Height / 2)).Should().BeCloseTo(outer.Y + (outer.Height / 2), 1);

        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task RegisterOwnedWindowAsync_WithUnknownOwner_Throws_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var window = MakeSmallWindow();

        var register = () => sut.RegisterOwnedWindowAsync(window, WindowCategory.Tool, new WindowId(1));

        _ = await register.Should().ThrowAsync<InvalidOperationException>().ConfigureAwait(true);
        _ = sut.OpenWindows.Should().BeEmpty();
        window.Close();
    });

    [TestMethod]
    public Task OwnedWindow_IsHiddenWhileItsOwnerIsMinimized_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);
        owner.Window.AppWindow.Show(activateWindow: false);
        owned.Window.AppWindow.Show(activateWindow: false);

        var hidden = WhenVisibilityIs(owned, visible: false);
        await owner.MinimizeAsync().ConfigureAwait(true);
        await hidden.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(true);

        var shown = WhenVisibilityIs(owned, visible: true);
        await owner.RestoreAsync().ConfigureAwait(true);
        await shown.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(true);

        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task OwnedWindow_IsNeverMinimizedAlone_Async() => EnqueueAsync(async () =>
    {
        // The decoration of the category would allow it.
        var decoration = new WindowDecorationOptions { Category = WindowCategory.Secondary, Buttons = WindowButtonsOptions.Default };
        var settings = new Mock<IWindowDecorationSettings>();
        _ = settings.Setup(s => s.GetEffectiveDecoration(It.IsAny<WindowCategory>())).Returns(decoration);
        var service = new Mock<ISettingsService<IWindowDecorationSettings>>();
        _ = service.Setup(s => s.Settings).Returns(settings.Object);
        using var sut = new WindowManagerService(this.HostingContext, [], this.LoggerFactory, router: null, service.Object);
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);

        await sut.MinimizeWindowAsync(owned.Id).ConfigureAwait(true);

        _ = owned.IsMinimized().Should().BeFalse();
        _ = owned.Decorations!.Buttons.ShowMinimize.Should().BeFalse();
        _ = ((OverlappedPresenter)owned.Window.AppWindow.Presenter).IsMinimizable.Should().BeFalse();

        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task CloseWindowAsync_AsksTheOwnerThenTheWindowsItOwns_AndClosesThemFirst_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);
        var second = await sut.RegisterOwnedWindowAsync(MakeSmallWindow("Second"), WindowCategory.Tool, owned.Id).ConfigureAwait(true);
        List<WindowId> asked = [];
        List<WindowId> closed = [];
        sut.WindowClosing += (_, args) => Note(asked, args.WindowId);
        sut.WindowClosed += (_, args) => Note(closed, args.WindowId);

        var result = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);

        _ = result.Should().BeTrue();
        _ = asked.Should().Equal(owner.Id, second.Id, owned.Id);
        _ = closed.Should().Equal(second.Id, owned.Id, owner.Id);
        _ = sut.OpenWindows.Should().BeEmpty();
    });

    [TestMethod]
    public Task CloseWindowAsync_WhenAnOwnedWindowRefuses_AllStayOpenAndCanCloseLater_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);
        var refuses = true;
        List<bool> ownerOutcomes = [];
        sut.WindowClosing += (_, args) =>
        {
            if (args.WindowId == owner.Id)
            {
                args.AddCompletionTask(approved => Note(ownerOutcomes, approved));
            }

            args.Cancel |= refuses && args.WindowId == owned.Id;
            return Task.CompletedTask;
        };

        _ = (await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true)).Should().BeFalse();
        _ = sut.OpenWindows.Should().HaveCount(2);

        refuses = false;
        _ = (await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true)).Should().BeTrue();
        _ = ownerOutcomes.Should().Equal(false, true);
    });

    [TestMethod]
    public Task CloseWindowAsync_WhenTheOwnerRefuses_ItsWindowsAreNotAsked_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, _) = await RegisterPairAsync(sut).ConfigureAwait(true);
        List<WindowId> asked = [];
        var refuses = true;
        sut.WindowClosing += (_, args) =>
        {
            args.Cancel |= refuses;
            return Note(asked, args.WindowId);
        };

        _ = (await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true)).Should().BeFalse();
        _ = asked.Should().Equal(owner.Id);

        refuses = false;
        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task CloseWindowAsync_OfAnOwnedWindow_LeavesItsOwnerOpen_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);

        _ = (await sut.CloseWindowAsync(owned.Id).ConfigureAwait(true)).Should().BeTrue();

        _ = sut.OpenWindows.Should().ContainSingle().Which.Id.Should().Be(owner.Id);
        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    // An application can close a window without the manager. Windows would destroy the owned window without a word.
    [TestMethod]
    public Task OwnedWindow_ClosesWhenItsOwnerIsClosedWithoutTheManager_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);
        List<WindowId> closed = [];
        sut.WindowClosed += (_, args) => Note(closed, args.WindowId);

        owner.Window.Close();

        _ = closed.Should().Equal(owned.Id, owner.Id);
        _ = sut.OpenWindows.Should().BeEmpty();
    });

    [TestMethod]
    public Task CloseAllWindowsAsync_AsksEachWindowOnce_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var (owner, owned) = await RegisterPairAsync(sut).ConfigureAwait(true);
        List<WindowId> asked = [];
        sut.WindowClosing += (_, args) => Note(asked, args.WindowId);

        await sut.CloseAllWindowsAsync().ConfigureAwait(true);

        _ = asked.Should().Equal(owner.Id, owned.Id);
        _ = sut.OpenWindows.Should().BeEmpty();
    });

    [TestMethod]
    public Task ToolWindow_ShowsItsTitleAndItsView_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var owner = await sut.RegisterWindowAsync(MakeSmallWindow("Owner")).ConfigureAwait(true);
        var view = new TextBlock { Text = "view" };
        var tool = new ToolWindow(sut) { Title = "Tool", View = view };
        _ = await sut.RegisterOwnedWindowAsync(tool, WindowCategory.Tool, owner.Id).ConfigureAwait(true);
        var loaded = new TaskCompletionSource();
        view.Loaded += (_, _) => loaded.TrySetResult();

        tool.Activate();
        await loaded.Task.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(true);

        _ = tool.View.Should().BeSameAs(view);
        _ = ((FrameworkElement)tool.Content).FindName("TitleText").Should()
            .BeOfType<TextBlock>().Which.Text.Should().Be("Tool");
        _ = tool.AppWindow.TitleBar.PreferredHeightOption.Should().Be(TitleBarHeightOption.Collapsed, "the window draws its one close button");

        _ = await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true);
    });

    [TestMethod]
    public Task ToolWindow_CloseButton_AsksAsTheSystemsDoes_Async() => EnqueueAsync(async () =>
    {
        using var sut = this.CreateService();
        var owner = await sut.RegisterWindowAsync(MakeSmallWindow("Owner")).ConfigureAwait(true);
        var tool = new ToolWindow(sut);
        var owned = await sut.RegisterOwnedWindowAsync(tool, WindowCategory.Tool, owner.Id).ConfigureAwait(true);
        var closeButton = (Button)((FrameworkElement)tool.Content).FindName("CloseButton");
        var asked = new TaskCompletionSource<WindowId>(TaskCreationOptions.RunContinuationsAsynchronously);
        var refuses = true;
        sut.WindowClosing += (_, args) =>
        {
            args.Cancel |= refuses;
            _ = asked.TrySetResult(args.WindowId);
            return Task.CompletedTask;
        };

        ((IInvokeProvider)new ButtonAutomationPeer(closeButton)).Invoke();

        _ = (await asked.Task.WaitAsync(Limit, this.TestContext.CancellationToken).ConfigureAwait(true)).Should().Be(owned.Id);
        _ = sut.OpenWindows.Should().HaveCount(2, "somebody refused");

        refuses = false;
        _ = (await sut.CloseWindowAsync(owner.Id).ConfigureAwait(true)).Should().BeTrue();
    });

    private static async Task<(IManagedWindow Owner, IManagedWindow Owned)> RegisterPairAsync(WindowManagerService sut)
    {
        var owner = await sut.RegisterWindowAsync(MakeSmallWindow("Owner")).ConfigureAwait(true);
        var owned = await sut.RegisterOwnedWindowAsync(MakeSmallWindow("Owned"), WindowCategory.Tool, owner.Id).ConfigureAwait(true);
        return (owner, owned);
    }

    private static Task Note<T>(List<T> notes, T note)
    {
        notes.Add(note);
        return Task.CompletedTask;
    }

    private static Task WhenVisibilityIs(IManagedWindow window, bool visible)
    {
        var reached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        window.Window.AppWindow.Changed += (sender, args) =>
        {
            if (args.DidVisibilityChange && sender.IsVisible == visible)
            {
                _ = reached.TrySetResult();
            }
        };
        return reached.Task;
    }
}
