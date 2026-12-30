// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Interop;
using Oxygen.Managed.Core.Compatibility;

namespace Oxygen.Editor.Runtime.Engine;

/// <content>Builds the configuration of the engine and changes its settings while it runs.</content>
internal sealed partial class NativeEngineSession
{
    /// <inheritdoc />
    public override int LoggingVerbosity
    {
        get => this.Runner.GetLoggingConfig(this.context).Verbosity;
        set => this.SetLoggingVerbosity(value);
    }

    /// <inheritdoc />
    public override uint MaxTargetFps => EngineConfig.MaxTargetFps;

    /// <inheritdoc />
    public override uint TargetFps
    {
        get => this.Runner.GetEngineConfig(this.context).TargetFps;
        set => this.Runner.SetTargetFps(this.context, value);
    }

    /// <inheritdoc />
    public override void SetVSyncEnabled(bool enabled) => this.Runner.SetVSyncEnabled(this.context, enabled);

    /// <inheritdoc />
    public override void SetAlwaysRenderPanes(bool alwaysRender)
    {
        if (!this.Runner.TrySetAlwaysRenderPanes(this.context, alwaysRender))
        {
            throw new InvalidOperationException("The native editor module is unavailable.");
        }
    }

    /// <inheritdoc />
    public override void RenderPanesOnce() => _ = this.Runner.TryRenderPanesOnce(this.context);

    /// <inheritdoc />
    public override void SetGroundGrid(GroundGridSettings settings)
    {
        if (!this.Runner.TrySetGroundGridConfig(this.context, NativeSessionConversions.ToNative(settings)))
        {
            throw new InvalidOperationException("The native editor module is unavailable.");
        }
    }

    /// <summary>Builds editor startup configuration using the discovered SDK's data locations.</summary>
    /// <param name="settings">Authored engine settings, including explicit path overrides.</param>
    /// <param name="workspace">The folder in which the engine keeps its files.</param>
    /// <param name="runtimeLibrary">The runtime library selected and retained by the compatibility lease.</param>
    /// <returns>The native startup configuration.</returns>
    internal static EditorEngineConfigManaged CreateConfig(IEngineStartupSettings settings, string workspace, string runtimeLibrary)
    {
        var sdkRoot = Path.GetDirectoryName(Path.GetDirectoryName(runtimeLibrary))
            ?? throw new ArgumentException("The runtime library must be inside the SDK bin directory.", nameof(runtimeLibrary));
        var installation = new EditorNativeInstallation(AppContext.BaseDirectory, sdkRoot, EditorNativeCompatibilityService.CurrentConfiguration);
        var config = ConfigFactory.CreateDefaultEditorEngineConfig();
        config.Engine.ApplicationName = EngineConstants.ApplicationName;
        config.Engine.TargetFps = EngineConstants.DefaultTargetFps;
        settings.ApplyTo(config);
        config.Engine.PathFinder ??= new PathFinderConfigManaged();
        config.Engine.PathFinder.Workspace = workspace;
        if (string.IsNullOrWhiteSpace(settings.Engine.PathFinder.ShaderLibraryPath))
        {
            var shaders = installation.ShaderLibraryPath;
            if (!File.Exists(shaders))
            {
                throw new FileNotFoundException("The installed engine shader archive is missing.", shaders);
            }

            config.Engine.PathFinder.ShaderLibraryPath = shaders;
        }

        // The engine mounts its content pak beneath every project mount and warns when the SDK lacks it.
        config.Engine.PathFinder.EngineContentPakPath = installation.EngineContentPakPath;

        // The editor is itself a client of its engine: it sends it the commands of the author.
        config.RemoteControl = true;
        config.Engine.EnableAssetLoader = true;
        return config;
    }

    private void SetLoggingVerbosity(int value)
    {
        var config = this.Runner.GetLoggingConfig(this.context);
        config.Verbosity = value;
        if (!this.Runner.ConfigureLogging(config))
        {
            throw new InvalidOperationException("Failed to configure native engine logging verbosity.");
        }
    }
}
