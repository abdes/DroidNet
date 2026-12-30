// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using System.Runtime.InteropServices;
using DroidNet.Hosting.WinUI;
using Microsoft.Extensions.Logging;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Interop;
using Oxygen.Managed.Core.Compatibility;

namespace Oxygen.Editor.Runtime.Engine;

/// <summary>Retains each native owner until its deterministic destruction succeeds.</summary>
/// <param name="hostingContext">The owning UI dispatcher, which must remain alive through native cleanup.</param>
/// <param name="workspace">The folder in which the engine keeps its files.</param>
/// <param name="artifacts">Verified files retained until all native ownership is released.</param>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Design", "CA1001:Types that own disposable fields should be disposable", Justification = "The service invokes explicit destruction stages independently and retains failed ownership for retry.")]
internal sealed partial class NativeEngineSession(HostingContext hostingContext, string workspace, NativeArtifactLease artifacts) : EngineSession
{
    private readonly Dictionary<Guid, SwapChainPanel> surfacePanels = [];
    private EngineRunner? runner;
    private EngineContext? context;
    private IRuntimeCommandTransport commands = null!;
    private Task? startup;

    /// <inheritdoc/>
    public override IRuntimeCommandTransport Commands => this.commands;

    /// <inheritdoc/>
    public override bool HasRunner => this.runner is not null;

    /// <inheritdoc/>
    public override bool HasContext => this.context is not null;

    /// <summary>Gets the initialized native runner.</summary>
    private EngineRunner Runner => this.runner ?? throw new InvalidOperationException("Engine runner is unavailable.");

    /// <inheritdoc/>
    public override void Initialize(IEngineStartupSettings settings, ILogger? logger)
    {
        var runtimeLibrary = artifacts.GetPath(NativeArtifactInventory.RuntimeId(EditorNativeCompatibilityService.CurrentConfiguration));
        var config = CreateConfig(settings, workspace, runtimeLibrary);
        this.runner = new EngineRunner();

        // Always apply the configured threshold so hosts without a managed logger (tests, tools)
        // do not inherit the native backend's verbose default.
        var logging = new LoggingConfig
        {
            Verbosity = Math.Clamp(settings.LoggingVerbosity, EngineConstants.MinLoggingVerbosity, EngineConstants.MaxLoggingVerbosity),
            IsColored = false,
            ModuleOverrides = string.Empty,
        };
        _ = logger is not null
            ? this.runner.ConfigureLogging(logging, logger)
            : this.runner.ConfigureLogging(logging);

        this.context = this.runner.CreateEngine(config);
        this.commands = new NativeRuntimeCommandTransport(this.context);
    }

    /// <inheritdoc/>
    public override Task RunAsync()
    {
        var loop = this.Runner.RunEngineAsync(this.context);
        this.startup = this.Runner.WaitForEngineReadyAsync();
        return loop;
    }

    /// <inheritdoc/>
    public override Task WaitForStartupAsync()
        => this.startup ?? throw new InvalidOperationException("The engine loop has not started.");

    /// <inheritdoc/>
    /// <remarks>The engine runs in this process, so its discovery file is the one of this process.</remarks>
    public override async Task<RemoteControlClient> ConnectAsync(CancellationToken cancellationToken)
    {
        using var process = Process.GetCurrentProcess();
        var endpoint = await RemoteControlEndpoint.WaitForAsync(process, EngineConstants.RemoteControlTimeout, cancellationToken).ConfigureAwait(false);
        return await RemoteControlClient.ConnectAsync(endpoint, EngineConstants.ApplicationName, owner: false, logger: null, cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public override void Stop()
    {
        this.DetachSurfacePanels();
        this.Runner.StopEngine(this.context);
    }

    /// <inheritdoc/>
    public override async Task CompleteLoopCleanupAsync()
    {
        await hostingContext.Dispatcher.DispatchAsync(async () =>
        {
            this.DetachSurfacePanels();
            await this.Runner.WaitForLoopCleanupAsync().ConfigureAwait(true);
        }).ConfigureAwait(false);
        _ = this.startup?.Exception;
    }

    /// <inheritdoc/>
    public override async Task<bool> RegisterSurfaceAsync(ViewportSurfaceKey key, SwapChainPanel panel)
    {
        var panelPointer = Marshal.GetIUnknownForObject(panel);
        try
        {
            this.surfacePanels.Add(key.ViewportId, panel);
            var (scale, width, height) = GetInitialDimensions(panel);
            return await this.Runner.TryRegisterSurfaceAsync(
                this.context,
                key.Owner.Value,
                key.ViewportId,
                key.DisplayName,
                panelPointer,
                width,
                height,
                scale).ConfigureAwait(true);
        }
        finally
        {
            _ = Marshal.Release(panelPointer);
        }
    }

    /// <inheritdoc/>
    public override Task<bool> UnregisterSurfaceAsync(Guid viewportId)
    {
        this.DetachSurfacePanel(viewportId);
        return this.Runner.TryUnregisterSurfaceAsync(viewportId);
    }

    /// <inheritdoc/>
    public override Task<bool> ResizeSurfaceAsync(Guid viewportId, uint width, uint height)
        => this.Runner.TryResizeSurfaceAsync(viewportId, width, height);

    /// <inheritdoc/>
    public override void DestroyContext()
    {
        this.context?.Dispose();
        this.context = null;
        this.commands = null!;
        this.ReleaseArtifactsIfDestroyed();
    }

    /// <inheritdoc/>
    public override void DestroyRunner()
    {
        if (this.runner is not null && !hostingContext.Dispatcher.HasThreadAccess)
        {
            throw new InvalidOperationException("Native runner destruction requires its UI dispatcher thread.");
        }

        this.DetachSurfacePanels();
        this.runner?.Dispose();
        this.runner = null;
        this.ReleaseArtifactsIfDestroyed();
    }

    private static (float Scale, uint Width, uint Height) GetInitialDimensions(SwapChainPanel panel)
    {
        var scale = (float)(panel.XamlRoot?.RasterizationScale ?? 1.0);
        var width = Math.Round(panel.ActualWidth * scale, MidpointRounding.ToEven);
        var height = Math.Round(panel.ActualHeight * scale, MidpointRounding.ToEven);
        if (!double.IsFinite(width) || !double.IsFinite(height) || width < 1 || height < 1)
        {
            return (1, 0, 0);
        }

        return (scale, Convert.ToUInt32(Math.Min(uint.MaxValue, width)), Convert.ToUInt32(Math.Min(uint.MaxValue, height)));
    }

    private void ReleaseArtifactsIfDestroyed()
    {
        if (this.runner is null && this.context is null)
        {
            artifacts.Dispose();
        }
    }
}
