// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using System.Globalization;
using AwesomeAssertions;
using DroidNet.Aura;
using DroidNet.Aura.Docking;
using DroidNet.Aura.Windowing;
using DroidNet.Coordinates;
using DroidNet.Docking;
using DroidNet.Docking.Controls;
using DroidNet.Docking.Layouts;
using DroidNet.Docking.Layouts.GridFlow;
using DroidNet.Docking.Workspace;
using DroidNet.TestHelpers;
using DroidNet.Tests;
using DryIoc;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;

namespace Oxygen.Editor.Benchmarks.UI.Tests.Workspace;

/// <summary>
/// How long a workspace takes to change between the layouts of a scene and of a material. The panels that float are in both, so the
/// time they add is that of closing their windows and making them again.
/// </summary>
[TestClass]
[ReleaseOnly]
public sealed partial class LayoutSwitchBenchmarks : VisualUserInterfaceTests
{
    private const int WarmUpSwitches = 6;
    private const int MeasuredSwitches = 40;

    private static readonly string[] Floating = ["log", "inspect"];

    public TestContext TestContext { get; set; } = null!;

    /// <summary>Changes between both layouts many times, and writes how long that took.</summary>
    /// <param name="floating">How many panels float.</param>
    /// <returns>A task for the test.</returns>
    [TestMethod]
    [TestCategory("Performance")]
    [DataRow(0)]
    [DataRow(2)]
    public Task ChangeBetweenTheLayoutsOfASceneAndAMaterial(int floating) => EnqueueAsync(async () =>
    {
        var content = new Border();
        await LoadTestContentAsync(content).ConfigureAwait(true);
        var main = VisualUserInterfaceTestsApp.MainWindow;
        using var container = CreateContainer();
        var windows = container.Resolve<IWindowManagerService>();
        _ = await windows.RegisterWindowAsync(main).ConfigureAwait(true);
        var host = container.Resolve<AuraDockingHostFactory>().CreateMainHost(() => main.AppWindow.Id, shown => content.Child = shown);
        using var workspace = new Workspace(host);

        // What the editor restores has the places of the floating windows.
        var scene = await workspace.DescribeAsync(CreateLayout(floating, "se", "props")).ConfigureAwait(true);
        var material = await workspace.DescribeAsync(CreateLayout(floating)).ConfigureAwait(true);

        var lostFocus = 0;
        main.Activated += (_, args) => lostFocus += args.WindowActivationState is WindowActivationState.Deactivated ? 1 : 0;
        List<Times> measured = [];
        using var collections = new GarbageCollections();
        for (var index = 0; index < WarmUpSwitches + MeasuredSwitches; index++)
        {
            await this.RestAsync(windows, floating).ConfigureAwait(true);
            main.Activate();
            await WaitForRenderAsync().ConfigureAwait(true);
            if (index == WarmUpSwitches)
            {
                lostFocus = 0;
            }

            var times = await workspace.SwitchAsync(index % 2 == 0 ? scene : material).ConfigureAwait(true);
            if (index >= WarmUpSwitches)
            {
                measured.Add(times);
            }
        }

        await this.RestAsync(windows, floating).ConfigureAwait(true);
        this.Write(floating, "until the change", measured.Select(static times => times.Prepared));
        this.Write(floating, "the change", measured.Select(static times => times.Changed - times.Prepared));
        this.Write(floating, "until two frames after it", measured.Select(static times => times.Shown));
        this.TestContext.WriteLine(string.Create(CultureInfo.InvariantCulture, $"Layout switch: floating={floating}; switches={MeasuredSwitches}; main_window_lost_focus={lostFocus}"));
        this.WriteSlowest(floating, measured, collections);
        var (made, alive) = await workspace.CountViewsAsync().ConfigureAwait(true);
        this.TestContext.WriteLine(string.Create(CultureInfo.InvariantCulture, $"Layout switch: floating={floating}; dock_views_made={made}; still_alive={alive}"));
    });

    private static Container CreateContainer()
    {
        var container = new Container(Rules.Default.With(FactoryMethod.ConstructorWithResolvableArguments));
        container.RegisterInstance(UiTestHosting.CreateStatusHosting());

        // Writing logs would be measured too.
        container.RegisterInstance<ILoggerFactory>(NullLoggerFactory.Instance);
        _ = container.WithAura(static options => options.WithDrag()).WithSpatialMapping().WithAuraDocking();
        return container;
    }

    // The panels at the bottom are in both layouts, and those at the right in that of scenes.
    private static DockingLayout CreateLayout(int floating, params string[] right)
    {
        var away = Floating[..floating];
        string[] bottom = ["content", "cook", "problems", .. Floating];
        var edges = new List<DockingEdge>();
        if (right.Length != 0)
        {
            edges.Add(new DockingEdge(AnchorPosition.Right, new DockingPart { Column = [.. right.Select(static id => new DockingPart { Panels = [new(id)], Shown = id, Width = "350" })] }));
        }

        edges.Add(new DockingEdge(
            AnchorPosition.Bottom,
            new DockingPart
            {
                Panels = [.. bottom.Select(id => new PanelPlace(id, away.Contains(id, StringComparer.Ordinal) ? PanelAbsence.Floating : null))],
                Shown = "content",
                Height = "250",
            }));
        return new DockingLayout(edges, [.. away.Select(static id => new FloatingPanels([new PanelPlace(id)], id, Host: null))]);
    }

    // Waits until the windows of the layout before are gone, and nothing is left to do.
    private async Task RestAsync(IWindowManagerService windows, int floating)
    {
        var waiting = Stopwatch.StartNew();
        while (windows.OpenWindows.Count(static window => window.Owner is not null) != floating)
        {
            _ = waiting.Elapsed.Should().BeLessThan(TimeSpan.FromSeconds(5), "each panel that floats has one window");
            await Task.Delay(10, this.TestContext.CancellationToken).ConfigureAwait(true);
        }

        await Task.Delay(100, this.TestContext.CancellationToken).ConfigureAwait(true);
    }

    private void Write(int floating, string what, IEnumerable<TimeSpan> times)
    {
        double[] sorted = [.. times.Select(static time => time.TotalMilliseconds).Order()];
        this.TestContext.WriteLine(string.Create(
            CultureInfo.InvariantCulture,
            $"Layout switch: floating={floating}; {what}: median_ms={sorted[sorted.Length / 2]:F1}; p95_ms={sorted[(int)(sorted.Length * 0.95)]:F1}; max_ms={sorted[^1]:F1}"));
    }

    // A collection of garbage can stop everything, so the slowest switches are told with theirs.
    private void WriteSlowest(int floating, List<Times> measured, GarbageCollections collections)
    {
        foreach (var (index, times) in measured.Index().OrderByDescending(static entry => entry.Item.Shown).Take(8))
        {
            this.TestContext.WriteLine(string.Create(
                CultureInfo.InvariantCulture,
                $"Layout switch: floating={floating}; slow switch {index}: prepared_ms={times.Prepared.TotalMilliseconds:F1}; changed_ms={times.Changed.TotalMilliseconds:F1}; shown_ms={times.Shown.TotalMilliseconds:F1}; stopped_ms={times.Stopped.TotalMilliseconds:F1}; collections=[{collections.Describe(times.CollectionsBefore, times.CollectionsAfter)}]"));
        }
    }

    // From the start of a switch: when everything is made and the old arrangement still shows, when the new one is in place, and when
    // it is drawn. Then how long the runtime stopped everything meanwhile, and its number of collections before and after.
    private readonly record struct Times(TimeSpan Prepared, TimeSpan Changed, TimeSpan Shown, TimeSpan Stopped, int CollectionsBefore, int CollectionsAfter);

    // A docker that is laid out as in a workspace window of the editor.
    private sealed class Workspace : IDisposable
    {
        private readonly Docker docker;
        private readonly List<WeakReference> views = [];
        private readonly GridFlowLayout layout;
        private readonly Stopwatch clock = new();
        private TimeSpan prepared;
        private TimeSpan changed;

        public Workspace(IDockingHost host)
        {
            this.docker = new Docker(host);
            this.layout = new GridFlowLayout(new DockViewFactory(this.views));
            var center = this.docker.CreateDock<CenterDock>();
            center.AdoptDockable(this.CreatePanel("document"));
            this.docker.Dock(center, new Anchor(AnchorPosition.Center));
            this.docker.LayoutChanged += (_, args) =>
            {
                if (args.Reason is LayoutChangeReason.Docking)
                {
                    this.prepared = this.clock.Elapsed;
                    this.docker.Layout(this.layout);
                    this.changed = this.clock.Elapsed;
                }
            };
        }

        public void Dispose() => this.docker.Dispose();

        public async Task<DockingLayout> DescribeAsync(DockingLayout first)
        {
            _ = await this.SwitchAsync(first).ConfigureAwait(true);
            return this.docker.DescribeLayout();
        }

        public async Task<Times> SwitchAsync(DockingLayout next)
        {
            var stoppedBefore = GC.GetTotalPauseDuration();
            var collectionsBefore = GC.CollectionCount(0);
            this.clock.Restart();
            await this.docker.RestoreLayoutAsync(next, this.CreatePanel).ConfigureAwait(true);
            await WaitForRenderAsync().ConfigureAwait(true);
            await WaitForRenderAsync().ConfigureAwait(true);
            return new Times(this.prepared, this.changed, this.clock.Elapsed, GC.GetTotalPauseDuration() - stoppedBefore, collectionsBefore, GC.CollectionCount(0));
        }

        // Those of the docks that are open are alive, and any other one is kept by mistake.
        public async Task<(int Made, int Alive)> CountViewsAsync()
        {
            // The views are released on this thread, so another one collects, and this one has time between the rounds.
            for (var round = 0; round < 3; round++)
            {
                await Task.Run(static () =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                }).ConfigureAwait(true);
                await Task.Delay(100).ConfigureAwait(true);
            }

            return (this.views.Count, this.views.Count(static view => view.IsAlive));
        }

        private Dockable CreatePanel(string id)
        {
            var panel = this.docker.CreateDockable<Dockable>(id);
            panel.ViewModel = id;
            return panel;
        }
    }

    private sealed class DockViewFactory(List<WeakReference> views) : IDockViewFactory
    {
        public UIElement CreateViewForDock(IDock dock)
        {
            UIElement view = dock is CenterDock
                ? new Border()
                : new DockPanel { VmToViewConverter = new PanelViews(), ViewModel = new DockPanelViewModel(dock) };
            views.Add(new WeakReference(view));
            return view;
        }
    }

    private sealed partial class PanelViews : IValueConverter
    {
        public object Convert(object value, Type targetType, object parameter, string language)
            => new ListView { ItemsSource = Enumerable.Range(1, 200).Select(line => string.Create(CultureInfo.InvariantCulture, $"{value} {line}")).ToList() };

        public object ConvertBack(object value, Type targetType, object parameter, string language) => throw new NotSupportedException();
    }
}
