// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.Engine;

/// <summary>
/// Defines the hard limits enforced by the engine when allocating Composition surfaces.
/// </summary>
public static class EngineConstants
{
    /// <summary>The name under which the editor's engine runs: in its log, and for the programs that send it commands.</summary>
    public const string ApplicationName = "Oxygen Editor";

    /// <summary>
    /// The folder of the engine in the editor's data folder: its workspace, with its variables, console history,
    /// scripts and captures. There is one for all projects of the user.
    /// </summary>
    public const string WorkspaceFolderName = "Engine";

    /// <summary>The default editor target frame rate: 0, no cap. The display paces frames when vsync is on.</summary>
    public const int DefaultTargetFps = 0;

    /// <summary>The frame-rate cap offered when the user first turns the cap on.</summary>
    public const int DefaultFrameRateCap = 60;

    /// <summary>
    /// The logging category of the native engine's messages. The engine's logging verbosity decides which of them it
    /// sends, so the host passes all of them through.
    /// </summary>
    public const string LogCategory = "Oxygen.Engine";

    /// <summary>The default native logging threshold (Warning): errors and warnings, nothing below.</summary>
    public const int DefaultLoggingVerbosity = -1;

    /// <summary>The minimum allowed logging verbosity for the native engine.</summary>
    public const int MinLoggingVerbosity = -9; // loguru's minimum verbosity

    /// <summary>The maximum allowed logging verbosity for the native engine.</summary>
    public const int MaxLoggingVerbosity = 9; // loguru's maximum verbosity

    /// <summary>The maximum number of simultaneously active surfaces supported by the native engine.</summary>
    public const int MaxTotalSurfaces = 8;

    /// <summary>The maximum number of composition surfaces a single owner may keep alive.</summary>
    public const int MaxSurfacesPerOwner = 4;

    /// <summary>How long the engine may take to open its remote control once it runs.</summary>
    public static readonly TimeSpan RemoteControlTimeout = TimeSpan.FromSeconds(10);
}
