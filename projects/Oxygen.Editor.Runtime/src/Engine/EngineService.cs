// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using DroidNet.Config;
using DroidNet.Hosting.WinUI;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Managed.Core.Compatibility;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Runtime.Engine;

// TODO: engine config options for InitializeAsync to be exposed via EngineService
// TODO: auto-tune the engine target FPS based on whether we have active views to render or not

/// <summary>
///     Application-wide coordinator that keeps the native engine alive and arbitrates access to
///     presentation surfaces and views used by the editor.
/// </summary>
public sealed partial class EngineService : IEngineService
{
    private readonly HostingContext hostingContext;
    private readonly IOperationResultPublisher operationResults;
    private readonly ILoggerFactory? loggerFactory;
    private readonly IEngineStartupSettings engineSettings;
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "CA2213:Disposable fields should be disposed", Justification = "Injected; the container that created it disposes it. The service only unsubscribes from it.")]
    private readonly ISettingsService<IEngineStartupSettings>? engineSettingsService;
    private readonly ILogger<EngineService> logger;

    // This gate has no wait handles and remains available for concurrent/repeated cleanup.
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "CA2213:Disposable fields should be disposed", Justification = "Cleanup remains callable after disposal; SemaphoreSlim.AvailableWaitHandle is never used.")]
    private readonly SemaphoreSlim lifecycleGate = new(1, 1);
    private readonly Func<CancellationToken, Task<EngineSession>> sessionFactory;
    private readonly System.Collections.Concurrent.ConcurrentDictionary<SurfaceOwnerId, int> ownerSurfaceCounts = new();
    private readonly System.Collections.Concurrent.ConcurrentDictionary<ViewportSurfaceKey, ViewportSurfaceLease> activeLeases = new();
    private readonly RuntimeCommandDispatcher commandDispatcher = new();
    private int reservedSurfaceCount;

    private EngineSession? session;
    private Task? engineLoopTask;
    private volatile EngineServiceState state = EngineServiceState.NoEngine;
    private volatile bool disposalRequested;
    private bool watchingEngineSettings;

    /// <summary>Initializes a new instance of the <see cref="EngineService"/> class.</summary>
    /// <param name="hostingContext">Provides access to the UI dispatcher context.</param>
    /// <param name="operationResults">Publishes structured runtime lifetime failures.</param>
    /// <param name="pathFinder">Knows the editor's data folder, which holds the workspace of the engine.</param>
    /// <param name="loggerFactory">Optional factory used to bridge native engine logging.</param>
    /// <param name="engineSettings">Editor native engine startup settings.</param>
    /// <param name="nativeCompatibility">Checks the SDK recorded by the Interop build before native loading.</param>
    public EngineService(
        HostingContext hostingContext,
        IOperationResultPublisher operationResults,
        IPathFinder pathFinder,
        ILoggerFactory? loggerFactory = null,
        ISettingsService<IEngineStartupSettings>? engineSettings = null,
        INativeCompatibilityService? nativeCompatibility = null)
        : this(hostingContext, operationResults, CompatibleSessions(hostingContext, pathFinder, nativeCompatibility), loggerFactory, engineSettings)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="EngineService"/> class with a native ownership factory.</summary>
    /// <param name="hostingContext">The UI context.</param>
    /// <param name="sessionFactory">Creates the native ownership boundary.</param>
    /// <param name="operationResults">The runtime diagnostics publisher.</param>
    /// <param name="loggerFactory">The optional logger factory.</param>
    /// <param name="engineSettings">The optional engine startup settings.</param>
    internal EngineService(HostingContext hostingContext, Func<EngineSession> sessionFactory, IOperationResultPublisher operationResults, ILoggerFactory? loggerFactory = null, ISettingsService<IEngineStartupSettings>? engineSettings = null)
        : this(hostingContext, operationResults, _ => Task.FromResult(sessionFactory()), loggerFactory, engineSettings)
    {
    }

    private EngineService(HostingContext hostingContext, IOperationResultPublisher operationResults, Func<CancellationToken, Task<EngineSession>> sessionFactory, ILoggerFactory? loggerFactory, ISettingsService<IEngineStartupSettings>? engineSettings)
    {
        this.hostingContext = hostingContext;
        this.operationResults = operationResults;
        this.sessionFactory = sessionFactory;
        this.loggerFactory = loggerFactory;
        this.engineSettingsService = engineSettings;
        this.engineSettings = engineSettings?.Settings ?? new EngineStartupSettings();
        this.logger = loggerFactory?.CreateLogger<EngineService>() ?? NullLogger<EngineService>.Instance;
        this.commands = new EngineCommands(this.QuitAsync);
    }

    /// <inheritdoc/>
    public event EventHandler<EngineStateChangedEventArgs>? StateChanged;

    /// <inheritdoc/>
    public EngineServiceState State => this.state is EngineServiceState.Running && this.engineLoopTask?.IsCompleted == true
        ? EngineServiceState.Faulted
        : this.state;

    /// <inheritdoc/>
    public int EngineLoggingVerbosity
    {
        get => this.EnsureIsReadyOrRunning().LoggingVerbosity;
        set => this.SetLoggingVerbosity(value);
    }

    /// <inheritdoc/>
    public uint MaxTargetFps => this.EnsureIsReadyOrRunning().MaxTargetFps;

    /// <inheritdoc/>
    public uint TargetFps
    {
        get => this.EnsureIsRunning().TargetFps;
        set => this.SetTargetFps(value);
    }

    /// <inheritdoc/>
    public int ActiveSurfaceCount
    {
        get
        {
            _ = this.EnsureIsReadyOrRunning();

            // Use the concurrent dictionary Count — represents reserved/known leases.
            return this.activeLeases.Count;
        }
    }

    /// <inheritdoc/>
    public IRuntimeWorldCommands WorldCommands => this.commandDispatcher;

    /// <inheritdoc/>
    public IRuntimeInputCommands InputCommands => this.commandDispatcher;

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Performance", "CA1859:Use concrete types when possible for improved performance", Justification = "The factory signature stays on the managed boundary so service construction does not require the native session type.")]
    [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
    private static EngineSession CreateNativeSession(HostingContext hostingContext, string workspace, NativeArtifactLease artifacts) => new NativeEngineSession(hostingContext, workspace, artifacts);

    private static Func<CancellationToken, Task<EngineSession>> CompatibleSessions(HostingContext hostingContext, IPathFinder pathFinder, INativeCompatibilityService? compatibility)
    {
        var workspace = Path.Combine(pathFinder.LocalAppData, EngineConstants.WorkspaceFolderName);
        return token => CreateCompatibleSessionAsync(hostingContext, workspace, compatibility, token);
    }

    private static async Task<EngineSession> CreateCompatibleSessionAsync(HostingContext hostingContext, string workspace, INativeCompatibilityService? compatibility, CancellationToken cancellationToken)
    {
        compatibility ??= EditorNativeCompatibilityService.ForCurrentProcess();
        var result = await compatibility.VerifyAsync(Guid.NewGuid(), cancellationToken).ConfigureAwait(false);
        if (!result.Succeeded)
        {
            throw new NativeCompatibilityException(result.Diagnostics);
        }

        var artifacts = result.Artifacts!;
        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            var interopPath = Path.Combine(AppContext.BaseDirectory, "DroidNet.Oxygen.Editor.Interop.dll");
            if (!string.Equals(artifacts.GetPath(NativeArtifactInventory.InteropId), interopPath, StringComparison.OrdinalIgnoreCase))
            {
                throw new NativeCompatibilityException(
                (DiagnosticRecord[])[
                    new DiagnosticRecord
                    {
                        OperationId = Guid.NewGuid(),
                        Domain = FailureDomain.RuntimeDiscovery,
                        Severity = DiagnosticSeverity.Error,
                        Code = NativeCompatibilityDiagnosticCodes.ArtifactMismatch,
                        Message = "Compatibility refers to a different editor Interop assembly.",
                        AffectedPath = interopPath,
                    },
                ]);
            }

            var directory = Path.GetDirectoryName(artifacts.GetPath(NativeArtifactInventory.RuntimeId(EditorNativeCompatibilityService.CurrentConfiguration)))!;
            var path = Environment.GetEnvironmentVariable("PATH");
            if (path?.Split(Path.PathSeparator).Contains(directory, StringComparer.OrdinalIgnoreCase) != true)
            {
                Environment.SetEnvironmentVariable("PATH", string.IsNullOrEmpty(path) ? directory : directory + Path.PathSeparator + path);
            }

            return CreateNativeSession(hostingContext, workspace, artifacts);
        }
        catch
        {
            await artifacts.DisposeAsync().ConfigureAwait(false);
            throw;
        }
    }

    private EngineSession EnsureIsReadyOrRunning()
    {
        this.EnsureInStates(EngineServiceState.Ready, EngineServiceState.Running);
        return this.session!;
    }

    private EngineSession EnsureIsRunning()
    {
        this.EnsureInStates(EngineServiceState.Running);
        return this.session!;
    }

    private void EnsureInStates(params EngineServiceState[] validStates)
    {
        ObjectDisposedException.ThrowIf(this.disposalRequested, this);
        if (Array.IndexOf(validStates, this.State) < 0)
        {
            var message = $"Engine must be in state: {string.Join(", ", validStates)}. Current state: {this.State}.";
            throw new InvalidOperationException(message);
        }
    }

    private void EnsureOnDispatcherThread()
    {
        if (!this.hostingContext.Dispatcher.HasThreadAccess)
        {
            throw new InvalidOperationException("Engine operations must be performed on the UI dispatcher thread.");
        }
    }

    private void SetLoggingVerbosity(int value)
    {
        if (value is < EngineConstants.MinLoggingVerbosity or > EngineConstants.MaxLoggingVerbosity)
        {
            throw new ArgumentOutOfRangeException(
                nameof(value),
                value,
                string.Create(CultureInfo.InvariantCulture, $"Logging verbosity must be between {EngineConstants.MinLoggingVerbosity} and {EngineConstants.MaxLoggingVerbosity}."));
        }

        var runner = this.EnsureIsReadyOrRunning();
        try
        {
            runner.LoggingVerbosity = value;

            this.LogLoggingVerbositySet(value);
        }
        catch (Exception ex)
        {
            this.LogSetLoggingVerbosityFailed(value, ex);
            throw;
        }
    }

    private void SetTargetFps(uint value)
    {
        var runner = this.EnsureIsRunning();
        var clamped = Math.Clamp(value, 0, this.MaxTargetFps);
        runner.TargetFps = clamped;
        this.LogTargetFpsSet(value, clamped);
    }
}
