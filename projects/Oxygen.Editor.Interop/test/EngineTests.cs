// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Interop;

namespace Oxygen.Editor.Interop.Tests;

[TestClass]
[ExcludeFromCodeCoverage]
[SuppressMessage(
    "Design",
    "CA1001:Types that own disposable fields should be disposable",
    Justification = "MSTest lifecycle takes care of that")]
[TestCategory(nameof(EngineRunner))]
public sealed class EngineTests
{
    // Loading the graphics takes a while when the computer is busy.
    private static readonly TimeSpan Timeout = TimeSpan.FromSeconds(30);

    private EngineRunner runner = null!; // Initialized in TestInitialize
    private DirectoryInfo workspace = null!; // Initialized in TestInitialize
    private SynchronizationContext? originalContext;
    private TestSynchronizationContext? uiContext;

    public TestContext TestContext { get; set; }

    [TestInitialize]
    public void Setup()
    {
        this.originalContext = SynchronizationContext.Current;
        this.uiContext = null;
        this.workspace = Directory.CreateTempSubdirectory("Oxygen-EngineTests-");

        this.runner = new EngineRunner();
        var ok = this.runner.ConfigureLogging(new LoggingConfig
        {
            Verbosity = 1, // INFO / DEBUG
            IsColored = false,
            ModuleOverrides = null,
        });
        _ = ok.Should().BeTrue("Logging configuration failed in test setup");
    }

    [TestCleanup]
    public void Teardown()
    {
        this.runner.Dispose();
        this.runner = null!;
        this.uiContext?.Dispose();
        SynchronizationContext.SetSynchronizationContext(this.originalContext);
        this.uiContext = null;
        this.originalContext = null;
        this.workspace.Delete(recursive: true);
    }

    [TestMethod]
    public void CreateEngine_ReturnsAContextWithTheConfiguration()
    {
        var ctx = this.CreateEngineUnderTest();

        _ = ctx.IsValid.Should().BeTrue();
        _ = this.runner.GetEngineConfig(ctx).TargetFps.Should().Be(30u, "this is what the engine will be started with");
    }

    /// <summary>The engine takes a new limit at the start of its next frame: 0 is none, and more than its maximum is the maximum.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task SetTargetFps_OfARunningEngine_IsTakenAndClamped()
    {
        var ctx = this.CreateEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);
        await this.WaitForStartAsync().ConfigureAwait(false);
        try
        {
            await this.SetTargetFpsAsync(ctx, 120u, taken: 120u).ConfigureAwait(false);
            await this.SetTargetFpsAsync(ctx, 10000u, taken: EngineConfig.MaxTargetFps).ConfigureAwait(false);
            await this.SetTargetFpsAsync(ctx, 0u, taken: 0u).ConfigureAwait(false);
        }
        finally
        {
            this.runner.StopEngine(ctx);
        }

        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
    }

    [TestMethod]
    public void CreateEngine_AfterDispose_ThrowsObjectDisposed()
    {
        this.runner.Dispose();
        var cfg = new EngineConfig();
        var act1 = () => this.runner.CreateEngine(cfg);
        _ = act1.Should().Throw<ObjectDisposedException>();
    }

    [TestMethod]
    public void CreateEngine_WithoutSynchronizationContext_ThrowsInvalidOperation()
    {
        SynchronizationContext.SetSynchronizationContext(syncContext: null);

        try
        {
            var act2 = () => this.runner.CreateEngine(new EngineConfig());
            _ = act2.Should().Throw<InvalidOperationException>();
        }
        finally
        {
            this.RestoreUiContext();
        }
    }

    [TestMethod]
    public async Task RunEngineAsync_ReturnsWhileTheEngineStartsAndEndsWithStopEngine()
    {
        var ctx = this.CreateEngineUnderTest();

        var runTask = this.runner.RunEngineAsync(ctx);

        _ = runTask.IsCompleted.Should().BeFalse("the engine runs on a thread of its own");
        await this.WaitForStartAsync().ConfigureAwait(false);
        _ = runTask.IsCompleted.Should().BeFalse("nobody has stopped it");
        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
    }

    /// <summary>A stop that comes before the start is over calls it off, which is no failure.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task StopEngine_WhileTheEngineStarts_EndsItWithoutAStartOrAFailure()
    {
        var ctx = this.CreateEngineUnderTest();
        this.runner.StopEngine(ctx);

        var runTask = this.runner.RunEngineAsync(ctx);
        var started = this.runner.WaitForEngineReadyAsync();

        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
        var waitForStart = () => started.WaitAsync(Timeout, this.TestContext.CancellationToken);
        _ = await waitForStart.Should().ThrowAsync<OperationCanceledException>().ConfigureAwait(false);
    }

    /// <summary>Another program that runs as the same user finds the engine and sends it commands, when it was asked to take them.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task RemoteControl_WhenAskedFor_TakesCommands()
    {
        var token = this.TestContext.CancellationToken;
        var ctx = this.CreateRemoteEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);
        await this.WaitForStartAsync().ConfigureAwait(false);

        using (var remote = await RemoteControlConnection.OpenAsync(token).ConfigureAwait(false))
        {
            var answer = await remote.RunAsync("cmd.list", arguments: null, token).ConfigureAwait(false);
            _ = answer!.ToJsonString().Should().Contain("ngin.quit").And.Contain("cmd.run");
        }

        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
        _ = File.Exists(RemoteControlConnection.DiscoveryFile).Should().BeFalse("nobody listens any more");
    }

    /// <summary>An engine that nobody has asked to take commands listens to nobody.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task RemoteControl_WhenNotAskedFor_IsClosed()
    {
        var ctx = this.CreateEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);
        await this.WaitForStartAsync().ConfigureAwait(false);

        _ = File.Exists(RemoteControlConnection.DiscoveryFile).Should().BeFalse();

        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
    }

    /// <summary>What was changed in the variables of an engine is there when the next one starts.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task ChangedVariable_IsKeptForTheNextRun()
    {
        _ = await this.RunCommandInANewEngineAsync("cvar.set", new JsonObject { ["name"] = "gfx.vsync", ["value"] = false }).ConfigureAwait(false);

        var answer = await this.RunCommandInANewEngineAsync("cvar.get", new JsonObject { ["name"] = "gfx.vsync" }).ConfigureAwait(false);

        _ = answer!["data"]!["value"]!.GetValue<bool>().Should().BeFalse();
    }

    /// <summary>The command that ends a program ends the engine, and another one can start in the same process.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task QuitCommand_EndsTheEngineAndLeavesRoomForAnother()
    {
        var token = this.TestContext.CancellationToken;
        var runTask = this.runner.RunEngineAsync(this.CreateRemoteEngineUnderTest());
        await this.WaitForStartAsync().ConfigureAwait(false);
        using (var remote = await RemoteControlConnection.OpenAsync(token).ConfigureAwait(false))
        {
            _ = await remote.RunAsync("ngin.quit", arguments: null, token).ConfigureAwait(false);
        }

        await this.WaitForEndAsync(runTask).ConfigureAwait(false);

        _ = await this.RunCommandInANewEngineAsync("cmd.list", arguments: null).ConfigureAwait(false);
    }

    [TestMethod]
    public async Task RunEngineAsync_SubsequentCallWhileRunningThrows()
    {
        var ctx = this.CreateEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);

        var act3 = () => this.runner.RunEngineAsync(ctx);
        _ = await act3.Should().ThrowAsync<InvalidOperationException>().ConfigureAwait(false);

        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
    }

    [TestMethod]
    public void RunEngineAsync_WithNullContext_ThrowsArgumentNullException()
    {
        var act6 = () => this.runner.RunEngineAsync(null!);
        _ = act6.Should().ThrowAsync<ArgumentNullException>();
    }

    [TestMethod]
    public void RunEngineAsync_AfterDispose_ThrowsObjectDisposedException()
    {
        var ctx = this.CreateEngineUnderTest();

        this.runner.Dispose();

        var act7 = () => this.runner.RunEngineAsync(ctx);
        _ = act7.Should().ThrowAsync<ObjectDisposedException>();
    }

    [TestMethod]
    public async Task RegisterSurfaceAsync_WithNullContext_ThrowsArgumentNullException()
    {
        var act8 = async () => await this.runner.TryRegisterSurfaceAsync(
            null!,
            Guid.NewGuid(),
            Guid.NewGuid(),
            "Viewport",
            new nint(1),
            0u,
            0u,
            1.0f).ConfigureAwait(false);

        _ = await act8.Should().ThrowAsync<ArgumentNullException>().ConfigureAwait(false);
    }

    [TestMethod]
    public async Task RegisterSurfaceAsync_WithoutARunningEngine_ReturnsFalse()
    {
        var ctx = this.CreateEngineUnderTest();

        var registered = await this.runner
            .TryRegisterSurfaceAsync(ctx, Guid.NewGuid(), Guid.NewGuid(), "Viewport", nint.Zero, 0u, 0u, 1.0f)
            .ConfigureAwait(false);

        _ = registered.Should().BeFalse();
    }

    [TestMethod]
    public async Task RegisterSurfaceAsync_AfterDispose_ThrowsObjectDisposedException()
    {
        var ctx = this.CreateEngineUnderTest();

        this.runner.Dispose();

        var act10 = async () => await this.runner.TryRegisterSurfaceAsync(
            ctx,
            Guid.NewGuid(),
            Guid.NewGuid(),
            "Viewport",
            new nint(1),
            0u,
            0u,
            1.0f).ConfigureAwait(false);

        _ = await act10.Should().ThrowAsync<ObjectDisposedException>().ConfigureAwait(false);
    }

    [TestMethod]
    public void RegisterSurfaceAsync_FromNonUiThread_ThrowsInvalidOperationException()
    {
        var ctx = this.CreateEngineUnderTest();

        var documentId = Guid.NewGuid();
        var viewportId = Guid.NewGuid();

        // A dedicated thread is never the one that created the engine; a thread-pool thread can be.
        InvalidOperationException? exception = null;
        var caller = new Thread(() =>
        {
            try
            {
                _ = this.runner.TryRegisterSurfaceAsync(ctx, documentId, viewportId, "Viewport", new nint(1), 0u, 0u, 1.0f);
            }
            catch (InvalidOperationException ex)
            {
                exception = ex;
            }
        });
        caller.Start();
        caller.Join();

        _ = exception.Should().NotBeNull("RegisterSurfaceAsync should enforce UI-thread invocation.");
    }

    [TestMethod]
    public async Task RegisterSurfaceAsync_StagedAndResolved_ReturnsTrue()
    {
        var ctx = this.CreateEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);

        // Registration belongs to the thread that has created the engine, so this thread waits.
        _ = ((IAsyncResult)this.runner.WaitForEngineReadyAsync()).AsyncWaitHandle.WaitOne(Timeout).Should().BeTrue();

        var documentId = Guid.NewGuid();
        var viewportId = Guid.NewGuid();

        try
        {
            var registered = await this.runner
                .TryRegisterSurfaceAsync(ctx, documentId, viewportId, "Viewport", IntPtr.Zero, 0u, 0u, 1.0f)
                .WaitAsync(TimeSpan.FromSeconds(2), this.TestContext.CancellationToken)
                .ConfigureAwait(false);
            _ = registered.Should().BeTrue("RegisterSurfaceAsync should resolve to true when staged and processed by the engine.");
        }
        finally
        {
            this.uiContext?.RunAll();
        }

        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
    }

    private EngineConfig CreateRunnableEngineConfig()
        => new()
        {
            TargetFps = 30,
            EnableAssetLoader = true,
            PathFinder = new PathFinderConfigManaged { Workspace = this.workspace.FullName },
        };

    private void EnsureUiContext()
    {
        this.uiContext ??= new TestSynchronizationContext(this.TestContext.CancellationToken);
        SynchronizationContext.SetSynchronizationContext(this.uiContext);
    }

    private void RestoreUiContext()
    {
        var contextToRestore = (SynchronizationContext?)this.uiContext ?? this.originalContext;
        SynchronizationContext.SetSynchronizationContext(contextToRestore);
    }

    // Nothing tells when a frame has started, so the engine is asked until it has the limit.
    private async Task SetTargetFpsAsync(EngineContext context, uint fps, uint taken)
    {
        this.runner.SetTargetFps(context, fps);
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(this.TestContext.CancellationToken);
        limit.CancelAfter(TimeSpan.FromSeconds(2));
        while (this.runner.GetEngineConfig(context).TargetFps != taken)
        {
            await Task.Delay(TimeSpan.FromMilliseconds(5), limit.Token).ConfigureAwait(false);
        }
    }

    private EngineContext CreateEngineUnderTest()
    {
        this.EnsureUiContext();
        return this.runner.CreateEngine(this.CreateRunnableEngineConfig());
    }

    private EngineContext CreateRemoteEngineUnderTest()
    {
        this.EnsureUiContext();
        return this.runner.CreateEngine(new EditorEngineConfigManaged { Engine = this.CreateRunnableEngineConfig(), RemoteControl = true });
    }

    private Task WaitForStartAsync()
        => this.runner.WaitForEngineReadyAsync().WaitAsync(Timeout, this.TestContext.CancellationToken);

    // The next engine can start only once the runner has cleaned up after this one, which it does on the UI thread.
    private async Task WaitForEndAsync(Task run)
    {
        await run.WaitAsync(Timeout, this.TestContext.CancellationToken).ConfigureAwait(false);
        _ = this.uiContext!.TryRunOne(Timeout).Should().BeTrue("the runner cleans up on the UI thread");
        await this.runner.WaitForLoopCleanupAsync().WaitAsync(Timeout, this.TestContext.CancellationToken).ConfigureAwait(false);
    }

    private async Task<JsonNode?> RunCommandInANewEngineAsync(string command, JsonObject? arguments)
    {
        var ctx = this.CreateRemoteEngineUnderTest();
        var runTask = this.runner.RunEngineAsync(ctx);
        await this.WaitForStartAsync().ConfigureAwait(false);
        JsonNode? answer;
        using (var remote = await RemoteControlConnection.OpenAsync(this.TestContext.CancellationToken).ConfigureAwait(false))
        {
            answer = await remote.RunAsync(command, arguments, this.TestContext.CancellationToken).ConfigureAwait(false);
        }

        this.runner.StopEngine(ctx);
        await this.WaitForEndAsync(runTask).ConfigureAwait(false);
        return answer;
    }

    private sealed class TestSynchronizationContext(CancellationToken cancellationToken) : SynchronizationContext, IDisposable
    {
        private readonly BlockingCollection<(SendOrPostCallback callback, object? state)> workItems = [];
        private readonly Lock gate = new();
        private bool disposed;

        /// <remarks>
        /// The engine can post after its test has finished and disposed this context; such a post belongs to no test
        /// and is dropped.
        /// </remarks>
        public override void Post(SendOrPostCallback d, object? state)
        {
            ArgumentNullException.ThrowIfNull(d);

            lock (this.gate)
            {
                if (this.disposed)
                {
                    return;
                }

                this.workItems.Add((d, state), cancellationToken);
            }
        }

        public bool TryRunOne(TimeSpan timeout)
        {
            var milliseconds = (int)Math.Min(int.MaxValue, Math.Max(0, timeout.TotalMilliseconds));
            if (!this.workItems.TryTake(out var work, milliseconds, cancellationToken))
            {
                return false;
            }

            work.callback(work.state);
            return true;
        }

        public void RunAll()
        {
            while (this.workItems.TryTake(out var work))
            {
                work.callback(work.state);
            }
        }

        public void Dispose()
        {
            lock (this.gate)
            {
                this.disposed = true;
            }

            this.workItems.Dispose();
        }
    }
}
