// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.WinUI;
using DroidNet.Docking;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Workspace;
using DroidNet.Hosting.WinUI;
using DroidNet.Tests;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Moq;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.Cooking.Unit.UI.Tests;

/// <summary>Exercises the real cooking panel's compact layout, native feedback, and scrolling.</summary>
[TestClass]
[TestCategory("UITest")]
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "MSTest discovers public test classes with the repository discovery configuration.")]
public sealed partial class CookingPanelControlTests : VisualUserInterfaceTests
{
    private Windows.Graphics.SizeInt32 originalWindowSize;

    /// <summary>Gets or sets the current test context.</summary>
    public TestContext TestContext { get; set; } = null!;

    /// <summary>Automation exposes the selected operation and asset names, types and statuses.</summary>
    /// <returns>The accessible-name regression.</returns>
    [TestMethod]
    public Task CookingAutomationNamesDescribeRunAndAsset() => EnqueueAsync(async () =>
    {
        using var session = CreateSession();
        using var model = CreateModel(session);
        model.SelectedRun!.IsAssetsView = true;
        var view = new CookingPanelView { ViewModel = model, Width = 960, Height = 600 };
        await LoadTestContentAsync(view).ConfigureAwait(true);
        await WaitForRenderAsync().ConfigureAwait(true);
        var runs = (ListView)view.FindName("RunList");
        var run = (ListViewItem)runs.ContainerFromItem(model.SelectedRun);
        var name = new ListViewItemAutomationPeer(run).GetName();
        _ = name.Should().Contain(model.SelectedRun.Name);
        _ = name.Should().Contain(model.SelectedRun.Kind);
        _ = name.Should().Contain(model.SelectedRun.Status);
        var assets = (ListView)view.FindName("CookAssets");
        var first = model.SelectedRun.Assets[0];
        assets.ScrollIntoView(first);
        await WaitForRenderAsync().ConfigureAwait(true);
        var item = (ListViewItem)assets.ContainerFromItem(first);
        _ = new ListViewItemAutomationPeer(item).GetName().Should().Be(first.AccessibleName);
        var snapshot = model.SelectedRun.Snapshot;
        model.SelectedRun.Apply(snapshot with
        {
            Revision = snapshot.Revision + 1,
            State = CookRunState.Cancelled,
            Assets = snapshot.Assets.SetItem(first.Asset.AssetUri, first.Asset with { State = CookAssetState.Cancelled }),
        });
        await WaitForRenderAsync().ConfigureAwait(true);
        _ = new ListViewItemAutomationPeer(run).GetName().Should().Be(model.SelectedRun.AccessibleName);
        _ = new ListViewItemAutomationPeer(item).GetName().Should().Be(first.AccessibleName);
    });

    /// <summary>Wide and narrow docks keep controls scoped and expanded content reachable.</summary>
    /// <param name="width">The dock width in device-independent pixels.</param>
    /// <param name="theme">The WinUI theme to render.</param>
    /// <param name="rasterizationScale">The effective XAML rasterization scale.</param>
    /// <returns>The asynchronous UI test.</returns>
    [TestMethod]
    [DataRow(960d, ElementTheme.Dark, 1d)]
    [DataRow(960d, ElementTheme.Dark, 1.5d)]
    [DataRow(960d, ElementTheme.Dark, 2d)]
    [DataRow(360d, ElementTheme.Light, 1d)]
    [DataRow(360d, ElementTheme.Light, 1.5d)]
    [DataRow(360d, ElementTheme.Light, 2d)]
    public Task CookingLayoutKeepsRecoveryAndOutputReachable(double width, ElementTheme theme, double rasterizationScale) => EnqueueAsync(async () =>
    {
        using var session = CreateSession();
        using var model = CreateModel(session);
        model.SelectedRun!.IsAssetsView = true;
        var view = new CookingPanelView { ViewModel = model, Width = width, Height = 340, RequestedTheme = theme };
        var host = (Border)XamlReader.Load("<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='{ThemeResource ApplicationPageBackgroundThemeBrush}' />");
        host.RequestedTheme = theme;
        host.Width = width;
        host.Height = 340;
        host.Child = view;
        using var scaledHost = new ScaledXamlHost();
        await scaledHost.LoadAsync(host, rasterizationScale, this.TestContext.CancellationToken).ConfigureAwait(true);
        var scale = view.XamlRoot.RasterizationScale;
        VisualUserInterfaceTestsApp.MainWindow.AppWindow.Resize(new Windows.Graphics.SizeInt32((int)(width * scale) + 40, (int)(340 * scale) + 80));
        await WaitForRenderAsync().ConfigureAwait(true);
        view.UpdateLayout();

        var toolbar = view.FindDescendant<DroidNet.Controls.ToolBar>()!;
        _ = toolbar.IsCompact.Should().BeTrue();
        _ = toolbar.Name.Should().Be("RunListToolbar");
        var showAll = view.FindDescendant<DroidNet.Controls.ToolBarToggleButton>()!;
        _ = showAll.Label.Should().Be("Show all");
        showAll.IsChecked = true;
        _ = model.ShowAll.Should().BeTrue();
        _ = view.FindDescendants().OfType<Button>().Should().NotContain(button => Equals(button.Content, "Cook project"));

        AssertCompactHeader(view);

        AssertShownViews(view);
        model.SelectedRun!.ViewIndex = CookingRunViewModel.IssuesView;
        await WaitForRenderAsync().ConfigureAwait(true);

        // A narrow list shows less than one issue; the list realizes rows beyond its viewport only as they scroll in.
        const string message = "Aerial Start must be 0 m or greater.";
        view.FindDescendant<ListView>(element => string.Equals(element.Name, "CookIssues", StringComparison.Ordinal))!
            .ScrollIntoView(model.SelectedRun.Issues.Single(item => string.Equals(item.Message, message, StringComparison.Ordinal)));
        await this.WaitForReadingAsync(() => FindText(view, message) is not null).ConfigureAwait(true);
        var row = FindText(view, message)!.FindAscendant<ListViewItem>()!;
        var action = row.FindDescendant<Button>(element => Equals(element.Content, "Go to property"))!;
        _ = action.Visibility.Should().Be(Visibility.Visible);
        _ = model.SelectedRun.Issues.Select(static item => item.Scope).Should().Equal("OtherScene", "Main");
        _ = model.SelectedRun.SelectedIssue.Should().BeSameAs(model.SelectedRun.Issues[0], "the first issue is selected by default");
        var details = view.FindDescendant<Border>(element => string.Equals(element.Name, "IssueDetails", StringComparison.Ordinal))!;
        _ = Grid.GetColumn(details).Should().Be(width >= 600 ? 1 : 0, "the details sit beside a wide list and below a narrow one");

        AssertResponsiveLayout(view, toolbar, width);
    });

    /// <summary>Inspection is inline with the selected run's recovery actions and does not submit another cook.</summary>
    /// <param name="width">The panel width in DIPs.</param>
    /// <returns>The asynchronous scoped-action regression.</returns>
    [TestMethod]
    [DataRow(360d)]
    [DataRow(960d)]
    public Task InspectButtonBelongsToTheSelectedRunHeader(double width) => EnqueueAsync(async () =>
    {
        var actions = new Mock<ICookRecovery>();
        _ = actions.Setup(value => value.InspectAsync(It.IsAny<CookRunSnapshot>())).ReturnsAsync(value: true);
        using var session = CreateSession();
        using var model = CreateModel(session, actions.Object);
        var selected = model.SelectedRun!;
        var snapshot = selected.Snapshot;
        var view = new CookingPanelView { ViewModel = model, Width = width, Height = 360 };
        await LoadTestContentAsync(view).ConfigureAwait(true);
        await WaitForRenderAsync().ConfigureAwait(true);
        var inspect = view.FindDescendant<Button>(button => string.Equals(button.Name, "InspectButton", StringComparison.Ordinal))!;
        var retry = view.FindDescendant<Button>(button => string.Equals(button.Name, "RetryButton", StringComparison.Ordinal))!;
        _ = inspect.Visibility.Should().Be(Visibility.Visible);
        var inspectPoint = inspect.TransformToVisual(view).TransformPoint(default);
        var retryPoint = retry.TransformToVisual(view).TransformPoint(default);
        _ = Math.Abs(inspectPoint.Y - retryPoint.Y).Should().BeLessThan(10);
        _ = inspectPoint.X.Should().BeGreaterThanOrEqualTo(retryPoint.X + retry.ActualWidth);
        _ = (inspectPoint.X + inspect.ActualWidth).Should().BeLessThanOrEqualTo(width);
        await model.InspectCommand.ExecuteAsync(parameter: null).ConfigureAwait(true);
        actions.Verify(value => value.InspectAsync(snapshot), Times.Once);
        _ = model.SelectedRun.Should().BeSameAs(selected);
        _ = selected.Snapshot.Should().BeSameAs(snapshot);
        selected.Apply(snapshot with { Revision = snapshot.Revision + 1, State = CookRunState.Cooking, CompletedAt = null });
        await WaitForRenderAsync().ConfigureAwait(true);
        _ = inspect.Visibility.Should().Be(Visibility.Collapsed);
        await model.InspectCommand.ExecuteAsync(parameter: null).ConfigureAwait(true);
        actions.Verify(value => value.InspectAsync(It.IsAny<CookRunSnapshot>()), Times.Once);
        await UnloadTestContentAsync(view).ConfigureAwait(true);
    });

    /// <summary>Imported output navigation stays in the selected run header and never happens automatically.</summary>
    /// <param name="width">The panel width in DIPs.</param>
    /// <returns>The asynchronous imported-output action regression.</returns>
    [TestMethod]
    [DataRow(360d)]
    [DataRow(960d)]
    public Task ImportedAssetsNavigationIsCompactAndExplicit(double width) => EnqueueAsync(async () =>
    {
        var actions = new Mock<ICookRecovery>();
        _ = actions.Setup(value => value.ShowImportedAssetsAsync(It.IsAny<CookRunSnapshot>())).ReturnsAsync(value: true);
        var source = AssetPath.Parse("/Content/Models/Model/model.gltf");
        var output = AssetPath.Parse("/Content/Models/Model/model.gltf/Mesh.ogeo");
        using var session = CreateSession();
        using var model = CreateModel(session, actions.Object, configure: snapshot => snapshot with
        {
            DisplayName = "Model",
            Diagnostics = [],
            Messages = [new(1, DateTimeOffset.UtcNow, DiagnosticSeverity.Info, "Import complete.")],
            State = CookRunState.Succeeded,
            Request = new(CookTargetKind.Asset, source) { IsReimport = true },
            Assets = System.Collections.Immutable.ImmutableDictionary<AssetPath, CookRunAsset>.Empty
                .Add(source, new(source, ContentCookAssetKind.ForeignSource, CookAssetState.Updated))
                .Add(output, new(output, ContentCookAssetKind.Geometry, CookAssetState.Updated)),
        });
        var selected = model.SelectedRun!;
        selected.IsAssetsView = true;
        var completed = selected.Snapshot;
        var view = new CookingPanelView { ViewModel = model, Width = width, Height = 360 };
        var host = (Border)XamlReader.Load("<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='{ThemeResource ApplicationPageBackgroundThemeBrush}' />");
        host.Width = width;
        host.Height = 360;
        host.Child = view;
        await LoadTestContentAsync(host).ConfigureAwait(true);
        var scale = view.XamlRoot.RasterizationScale;
        VisualUserInterfaceTestsApp.MainWindow.AppWindow.Resize(new((int)(width * scale) + 40, (int)(360 * scale) + 80));
        await WaitForRenderAsync().ConfigureAwait(true);
        actions.Verify(value => value.ShowImportedAssetsAsync(It.IsAny<CookRunSnapshot>()), Times.Never);
        var button = view.FindDescendant<Button>(item => string.Equals(item.Name, "ShowImportedAssetsButton", StringComparison.Ordinal))!;
        var inspect = view.FindDescendant<Button>(item => string.Equals(item.Name, "InspectButton", StringComparison.Ordinal))!;
        _ = button.Visibility.Should().Be(Visibility.Visible);
        _ = ToolTipService.GetToolTip(button).Should().Be("Show imported assets in Content Explorer");
        var point = button.TransformToVisual(view).TransformPoint(default);
        var inspectPoint = inspect.TransformToVisual(view).TransformPoint(default);
        _ = point.X.Should().BeGreaterThanOrEqualTo(inspectPoint.X + inspect.ActualWidth);
        _ = (point.X + button.ActualWidth).Should().BeLessThanOrEqualTo(width);

        await model.ShowImportedAssetsCommand.ExecuteAsync(parameter: null).ConfigureAwait(true);
        actions.Verify(value => value.ShowImportedAssetsAsync(completed), Times.Once);
        _ = model.SelectedRun.Should().BeSameAs(selected);
        selected.Apply(completed with { Revision = completed.Revision + 1, State = CookRunState.Failed });
        await WaitForRenderAsync().ConfigureAwait(true);
        _ = button.Visibility.Should().Be(Visibility.Collapsed);
        await UnloadTestContentAsync(host).ConfigureAwait(true);
    });

    /// <summary>Failure icons use the platform's semantic critical brush in both themes.</summary>
    /// <param name="theme">The theme to resolve.</param>
    /// <returns>The asynchronous UI test.</returns>
    [TestMethod]
    [DataRow(ElementTheme.Dark)]
    [DataRow(ElementTheme.Light)]
    public Task FailedStatusUsesWinUiCriticalColour(ElementTheme theme) => EnqueueAsync(async () =>
    {
        var reference = (Border)XamlReader.Load("<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='{ThemeResource SystemFillColorCriticalBrush}' Width='1' Height='1' />");
        var status = new CookingStatusIndicator { State = CookRunState.Failed };
        var root = new StackPanel { RequestedTheme = theme, Children = { reference, status } };
        await LoadTestContentAsync(root).ConfigureAwait(true);
        await WaitForRenderAsync().ConfigureAwait(true);
        _ = status.ActualTheme.Should().Be(theme);
        var icon = status.FindDescendant<FontIcon>()!;
        _ = ((SolidColorBrush)icon.Foreground).Color.Should().Be(((SolidColorBrush)reference.Background).Color);
    });

    /// <summary>Recovery activation waits for the initiating menu event to return and selects the requested run.</summary>
    /// <returns>The asynchronous attention regression.</returns>
    [TestMethod]
    public Task RequestedAttentionSelectsTheRunAfterTheInitiatingEvent() => EnqueueAsync(async () =>
    {
        var runs = new Mock<ICookRunService>();
        using var session = CreateSession();
        using var model = CreateModel(session, runService: runs);
        var next = model.SelectedRun!.Snapshot with { OperationId = Guid.NewGuid(), State = CookRunState.Queued, CompletedAt = null };
        var revealed = new TaskCompletionSource<Guid>(TaskCreationOptions.RunContinuationsAsynchronously);
        model.RevealRequested += (_, _) => revealed.TrySetResult(model.SelectedRun!.Snapshot.OperationId);
        runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(next, reveal: true));
        _ = revealed.Task.IsCompleted.Should().BeFalse();
        _ = (await revealed.Task.WaitAsync(TimeSpan.FromSeconds(5), this.TestContext.CancellationToken).ConfigureAwait(true)).Should().Be(next.OperationId);
    });

    /// <summary>Automatic runs appear without taking selection, with successful history available through Show all.</summary>
    /// <returns>The asynchronous automatic history regression.</returns>
    [TestMethod]
    public Task AutomaticCooksAreVisibleWhileRunningAndRetainedInShowAll() => EnqueueAsync(async () =>
    {
        var runs = new Mock<ICookRunService>();
        using var session = CreateSession();
        using var model = CreateModel(session, runService: runs);
        var selected = model.SelectedRun;
        var snapshot = selected!.Snapshot with
        {
            OperationId = Guid.NewGuid(),
            DisplayName = "SavedScene",
            Request = new(CookTargetKind.Asset, AssetPath.Parse("/Content/Scenes/SavedScene.oscene"), IsAutomatic: true),
            State = CookRunState.Queued,
            CompletedAt = null,
            Diagnostics = [],
            Revision = 0,
        };
        var reveals = 0;
        model.RevealRequested += (_, _) => ++reveals;
        var view = new CookingPanelView { ViewModel = model, Width = 960, Height = 340 };
        await LoadTestContentAsync(view).ConfigureAwait(true);
        runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(snapshot));
        await WaitForCookingUiAsync(() => model.Runs.Any(item => item.Snapshot.OperationId == snapshot.OperationId), this.TestContext.CancellationToken).ConfigureAwait(true);
        _ = model.Runs.Should().Contain(item => item.Snapshot.OperationId == snapshot.OperationId);
        _ = view.FindDescendants().OfType<TextBlock>().Should().Contain(item => item.Text == "SavedScene");
        _ = model.SelectedRun.Should().BeSameAs(selected);
        runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(snapshot with { State = CookRunState.Succeeded, CompletedAt = DateTimeOffset.UtcNow, Revision = 1 }));
        await WaitForCookingUiAsync(() => model.Runs.All(item => item.Snapshot.OperationId != snapshot.OperationId), this.TestContext.CancellationToken).ConfigureAwait(true);
        _ = model.Runs.Should().NotContain(item => item.Snapshot.OperationId == snapshot.OperationId);
        model.ShowAll = true;
        await WaitForRenderAsync().ConfigureAwait(true);
        _ = view.FindDescendants().OfType<TextBlock>().Should().Contain(item => item.Text == "SavedScene");
        _ = reveals.Should().Be(0);
    });

    /// <summary>Cook attention changes the actual dock tab and visible content, including after returning to the browser.</summary>
    /// <returns>The asynchronous dock activation regression.</returns>
    [TestMethod]
    public Task CookingAttentionActivatesTheRenderedDockAtStartAndCompletion() => EnqueueAsync(async () =>
    {
        var runs = new Mock<ICookRunService>();
        using var session = CreateSession();
        using var model = CreateModel(session, runService: runs);
        using var docker = new Docker(new FixedDockingHost(_ => { }));
        var dock = docker.CreateDock<ToolDock>();
        var browser = docker.CreateDockable<Dockable>("browser");
        var cooking = docker.CreateDockable<Dockable>("cooking");
        var browserView = new TextBlock { Text = "Content Explorer" };
        var cookingView = new CookingPanelView { ViewModel = model };
        browser.ViewModel = browserView;
        cooking.ViewModel = cookingView;
        dock.AdoptDockable(browser);
        dock.AdoptDockable(cooking);
        docker.Dock(dock, new AnchorBottom());
        browser.IsActive = true;
        var converter = new Mock<Microsoft.UI.Xaml.Data.IValueConverter>();
        _ = converter.Setup(value => value.Convert(It.IsAny<object>(), It.IsAny<Type>(), It.IsAny<object>(), It.IsAny<string>()))
            .Returns((object value, Type _, object _, string _) => value);
        var resources = Application.Current.Resources;
        var hadConverter = resources.TryGetValue("VmToViewConverter", out var previousConverter);
        resources["VmToViewConverter"] = converter.Object;
        var dockModel = new DockPanelViewModel(dock);
        try
        {
            var panel = new DockPanel { VmToViewConverter = converter.Object, ViewModel = dockModel, Width = 960, Height = 340 };
            model.RevealRequested += (_, _) =>
            {
                docker.PinDock(dock);
                cooking.IsActive = true;
            };
            await LoadTestContentAsync(panel).ConfigureAwait(true);
            await WaitForRenderAsync().ConfigureAwait(true);
            var tabs = panel.FindDescendant<DockableTabsBar>()!;
            _ = tabs.ActiveDockable.Should().Be(browser);
            _ = panel.FindDescendants().Should().Contain(browserView);

            await VerifyDockAttentionAsync(runs, model, dock, browser, cooking, browserView, cookingView, panel, tabs).ConfigureAwait(true);
        }
        finally
        {
            dockModel.IsActive = false;
            if (hadConverter)
            {
                resources["VmToViewConverter"] = previousConverter;
            }
            else
            {
                _ = resources.Remove("VmToViewConverter");
            }
        }
    });

    /// <summary>Long Output and Assets views stay inside the pane and scroll by themselves, realizing only visible rows.</summary>
    /// <returns>The asynchronous UI test.</returns>
    [TestMethod]
    public Task LongViewsAreBoundedAndVirtualized() => EnqueueAsync(static async () =>
    {
        using var session = CreateSession();
        using var model = CreateModel(session);
        var run = model.SelectedRun!;
        var snapshot = run.Snapshot;
        var assets = snapshot.Assets;
        for (var index = 0; index < 400; index++)
        {
            var uri = AssetPath.Parse(string.Create(System.Globalization.CultureInfo.InvariantCulture, $"/Content/Materials/Material{index}.omat"));
            assets = assets.Add(uri, new(uri, ContentCookAssetKind.Material, CookAssetState.Skipped));
        }

        run.Apply(snapshot with
        {
            Revision = snapshot.Revision + 1,
            Assets = assets,
            Messages = snapshot.Messages.AddRange(Enumerable.Range(0, 400).Select(index => new CookRunMessage(index + 3, DateTimeOffset.UtcNow, DiagnosticSeverity.Info, string.Create(System.Globalization.CultureInfo.InvariantCulture, $"Checking asset {index}.")))),
        });
        var view = new CookingPanelView { ViewModel = model, Width = 700, Height = 340 };
        await LoadTestContentAsync(view).ConfigureAwait(true);
        await WaitForRenderAsync().ConfigureAwait(true);
        view.UpdateLayout();
        var output = view.FindDescendant<DroidNet.Controls.OutputConsole.OutputConsoleView>()!;
        var outputList = output.FindDescendant<ListView>()!;
        _ = output.ActualHeight.Should().BeLessThan(340);
        _ = outputList.FindDescendant<ScrollViewer>()!.ScrollableHeight.Should().BePositive();
        _ = outputList.FindDescendants().OfType<ListViewItem>().Should().HaveCountLessThan(100);

        run.IsAssetsView = true;
        await WaitForRenderAsync().ConfigureAwait(true);
        view.UpdateLayout();
        var list = view.FindDescendant<ListView>(element => string.Equals(element.Name, "CookAssets", StringComparison.Ordinal))!;
        _ = list.ActualHeight.Should().BeLessThan(340);
        _ = list.FindDescendant<ScrollViewer>()!.ScrollableHeight.Should().BePositive();
        _ = list.FindDescendants().OfType<ListViewItem>().Should().HaveCountLessThan(100);
    });

    /// <summary>Reused assets are a count until asked for; changed and failed assets are listed.</summary>
    /// <returns>The asset-listing regression on the UI thread.</returns>
    [TestMethod]
    public Task AssetsViewListsReusedAssetsOnlyOnRequest() => EnqueueAsync(() =>
    {
        using var session = CreateSession();
        using var model = CreateModel(session);
        var run = model.SelectedRun!;
        var snapshot = run.Snapshot;
        var assets = snapshot.Assets;
        for (var index = 0; index < 5; index++)
        {
            var uri = AssetPath.Parse(string.Create(System.Globalization.CultureInfo.InvariantCulture, $"/Content/Materials/Material{index}.omat"));
            assets = assets.Add(uri, new(uri, ContentCookAssetKind.Material, CookAssetState.Reused));
        }

        run.Apply(snapshot with { Revision = snapshot.Revision + 1, Assets = assets });
        _ = run.Assets.Should().ContainSingle(row => row.Asset.State == CookAssetState.Failed);
        _ = run.Assets.Should().NotContain(row => row.IsReused);
        _ = run.Summary.Should().Contain("5 reused").And.Contain("1 failed");
        _ = run.AssetsLabel.Should().Contain("6");

        run.ShowReused = true;
        _ = run.Assets.Should().HaveCount(6);
        _ = run.Assets.Select(static row => row.Asset.AssetUri).Should().BeInAscendingOrder();
        run.ShowReused = false;
        _ = run.Assets.Should().ContainSingle();
    });

    /// <summary>A burst paints only its latest snapshot while retaining every asset and output message.</summary>
    /// <returns>The asynchronous progress-coalescing regression.</returns>
    [TestMethod]
    public Task ProgressBurstsPreserveTranscriptAndAssetRowsWithoutRepeatedProjection() => EnqueueAsync(async () =>
    {
        var runs = new Mock<ICookRunService>();
        using var session = CreateSession();
        using var model = CreateModel(session, runService: runs);
        var selected = model.SelectedRun!;
        var snapshot = selected.Snapshot;
        var originalMessages = selected.Output.Count;
        var originalAssets = selected.Assets.Count;
        var updates = 0;
        selected.PropertyChanged += (_, _) => ++updates;
        for (var index = 0; index < 1000; index++)
        {
            var uri = AssetPath.Parse("/Content/Materials/M" + index.ToString(System.Globalization.CultureInfo.InvariantCulture) + ".omat");
            snapshot = snapshot with
            {
                Revision = snapshot.Revision + 1,
                Assets = snapshot.Assets.Add(uri, new(uri, ContentCookAssetKind.Material, CookAssetState.Preparing)),
                Messages = snapshot.Messages.Add(new(snapshot.Messages.Count + 1, DateTimeOffset.UtcNow, DiagnosticSeverity.Info, "Preparing " + uri)),
            };
            runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(snapshot));
        }

        _ = updates.Should().Be(0);
        await WaitForCookingUiAsync(() => selected.Snapshot.Revision == snapshot.Revision, this.TestContext.CancellationToken).ConfigureAwait(true);
        _ = updates.Should().Be(1);
        _ = model.SelectedRun.Should().BeSameAs(selected);
        _ = selected.Output.Should().HaveCount(originalMessages + 1000);
        _ = selected.Assets.Should().HaveCount(originalAssets + 1000);
        var retained = selected.Assets[^1];
        var removed = selected.Assets[0].Asset.AssetUri;
        runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(snapshot with { Revision = snapshot.Revision + 1, Assets = snapshot.Assets.Remove(removed) }));
        await WaitForCookingUiAsync(() => selected.Snapshot.Revision == snapshot.Revision + 1, this.TestContext.CancellationToken).ConfigureAwait(true);
        _ = selected.Assets.Should().NotContain(row => row.Asset.AssetUri == removed).And.Contain(retained);
    });

    /// <inheritdoc />
    protected override void TestSetup() => this.originalWindowSize = VisualUserInterfaceTestsApp.MainWindow.AppWindow.Size;

    /// <inheritdoc />
    protected override async Task TestCleanupAsync()
    {
        VisualUserInterfaceTestsApp.MainWindow.AppWindow.Resize(this.originalWindowSize);
        await WaitForRenderAsync().ConfigureAwait(true);
    }

    private static async Task VerifyDockAttentionAsync(Mock<ICookRunService> runs, CookingPanelViewModel model, ToolDock dock, Dockable browser, Dockable cooking, TextBlock browserView, CookingPanelView cookingView, DockPanel panel, DockableTabsBar tabs)
    {
        foreach (var state in new[] { CookRunState.Queued, CookRunState.Succeeded })
        {
            tabs.ActiveDockable = browser;
            await WaitForRenderAsync().ConfigureAwait(true);
            _ = dock.ActiveDockable.Should().Be(browser);
            var next = model.SelectedRun!.Snapshot with { State = state, Revision = model.SelectedRun.Snapshot.Revision + 1 };
            runs.Raise(value => value.RunChanged += null, new CookRunChangedEventArgs(next, reveal: true));

            // The panel applies a run change from a low-priority dispatcher callback, then the tab bar follows on a
            // later layout pass; a fixed number of render passes can end before either.
            await WaitForCookingUiAsync(() => ReferenceEquals(tabs.ActiveDockable, cooking), CancellationToken.None).ConfigureAwait(true);
            await WaitForRenderAsync().ConfigureAwait(true);
            _ = tabs.ActiveDockable.Should().Be(cooking);
            _ = panel.FindDescendants().Should().Contain(cookingView).And.NotContain(browserView);
            _ = dock.Dockables.Count(value => value.IsActive).Should().Be(1);
        }
    }

    private static async Task WaitForCookingUiAsync(Func<bool> ready, CancellationToken cancellationToken)
    {
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeout.CancelAfter(TimeSpan.FromSeconds(5));
        while (!ready())
        {
            await Task.Delay(10, timeout.Token).ConfigureAwait(true);
        }

        await WaitForRenderAsync().ConfigureAwait(true);
    }

    private static void AssertShownViews(CookingPanelView view)
    {
        var output = view.FindDescendant<DroidNet.Controls.OutputConsole.OutputConsoleView>()!;
        var assets = view.FindDescendant<ListView>(element => string.Equals(element.Name, "CookAssets", StringComparison.Ordinal))!;
        var run = view.ViewModel!.SelectedRun!;
        _ = run.IsAssetsView.Should().BeTrue();
        _ = output.Visibility.Should().Be(Visibility.Collapsed);
        _ = assets.Visibility.Should().Be(Visibility.Visible);
        _ = assets.ActualHeight.Should().BeGreaterThanOrEqualTo(96);
        _ = assets.Items.Should().HaveCount(run.Assets.Count).And.NotBeEmpty();
    }

    private static void AssertCompactHeader(CookingPanelView view)
    {
        var title = view.FindDescendant<TextBlock>(element => string.Equals(element.Name, "RunTitle", StringComparison.Ordinal))!;
        _ = title.Text.Should().Be("Vortex (Project)");
        var pill = view.FindDescendant<CookingStatusIndicator>(element => string.Equals(element.Name, "RunStatus", StringComparison.Ordinal))!;
        var retry = view.FindDescendant<Button>(element => string.Equals(element.Name, "RetryButton", StringComparison.Ordinal))!;
        var pillPoint = pill.TransformToVisual(view).TransformPoint(default);
        var retryPoint = retry.TransformToVisual(view).TransformPoint(default);
        _ = Math.Abs(pillPoint.Y - retryPoint.Y).Should().BeLessThan(10);
        _ = (retryPoint.X - pillPoint.X - pill.ActualWidth).Should().BeInRange(0, 16);
    }

    private static void AssertResponsiveLayout(CookingPanelView view, DroidNet.Controls.ToolBar toolbar, double width)
    {
        if (width > 560)
        {
            var list = view.FindDescendant<ListView>(element => string.Equals(element.Name, "RunList", StringComparison.Ordinal))!;
            _ = toolbar.ActualWidth.Should().BeLessThanOrEqualTo(list.ActualWidth);
        }
        else
        {
            _ = view.FindDescendant<ComboBox>(element => string.Equals(element.Name, "NarrowRunPicker", StringComparison.Ordinal))!.Visibility.Should().Be(Visibility.Visible);
            _ = view.FindDescendant<Grid>(element => string.Equals(element.Name, "DetailsHost", StringComparison.Ordinal))!.ActualWidth.Should().BeLessThanOrEqualTo(width);
        }
    }

    private static TextBlock? FindText(CookingPanelView view, string text)
        => view.FindDescendant<TextBlock>(element => string.Equals(element.Text, text, StringComparison.Ordinal));

    private static TestSession CreateSession()
        => new(TestProject.Create(new MockFileSystem(), Path.GetTempPath()).Context with { ProjectId = Guid.NewGuid(), Name = "Vortex", Mounts = [] });

    private static CookingPanelViewModel CreateModel(TestSession session, ICookRecovery? actions = null, Mock<ICookRunService>? runService = null, Func<CookRunSnapshot, CookRunSnapshot>? configure = null)
    {
        var projectId = session.Context.ProjectId;
        var operationId = Guid.NewGuid();
        DiagnosticRecord Issue(string name, string message) => new()
        {
            OperationId = operationId,
            Domain = FailureDomain.ContentPipeline,
            Severity = DiagnosticSeverity.Error,
            Code = "UI.Cook.InvalidInput",
            Message = message,
            AffectedVirtualPath = $"/Content/Scenes/{name}.oscene.json",
            AffectedEntity = new AffectedScope { SceneName = name },
            SuggestedAction = new PrimaryAction { ActionId = "Cook.GoToProperty", Label = "Go to property", Kind = PrimaryActionKind.Custom },
        };
        var run = new CookRunSnapshot
        {
            OperationId = operationId,
            ProjectId = projectId,
            ProjectRoot = FileSystemPath.From(Path.GetTempPath()),
            DisplayName = "Vortex",
            Request = new(CookTargetKind.Project, ScopeUri: null),
            State = CookRunState.Failed,
            CompletedAt = DateTimeOffset.UtcNow,
            Diagnostics = [Issue("Main", "Aerial Start must be 0 m or greater."), Issue("OtherScene", "A referenced geometry could not be loaded.")],
        };
        var mainUri = AssetPath.Parse("/Content/Scenes/Main.oscene");
        run = run with
        {
            Assets = run.Assets.Add(mainUri, new(mainUri, ContentCookAssetKind.Scene, CookAssetState.Failed)),
            Messages = run.Messages.Add(new(1, DateTimeOffset.UtcNow, DiagnosticSeverity.Info, "Checking saved inputs."))
                .Add(new(2, DateTimeOffset.UtcNow, DiagnosticSeverity.Error, "Aerial Start must be 0 m or greater.")),
        };
        run = configure?.Invoke(run) ?? run;
        var runs = runService ?? new Mock<ICookRunService>();
        _ = runs.SetupGet(service => service.Runs).Returns([run]);
        var dispatcher = DispatcherQueue.GetForCurrentThread();
        var hosting = new HostingContext { Application = Application.Current, Dispatcher = dispatcher, DispatcherScheduler = new System.Reactive.Concurrency.DispatcherQueueScheduler(dispatcher) };
        return new(runs.Object, Mock.Of<IContentPipelineService>(), session, actions ?? Mock.Of<ICookRecovery>(), hosting, new KeptStates(new InMemoryEditorSettings()));
    }
}
