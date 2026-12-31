// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;
using Microsoft.UI;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Services;

/// <summary>Logging helpers for <see cref="WindowPlacementService"/>.</summary>
public sealed partial class WindowPlacementService
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Window {Window} of kind {Kind} opened where the last one was closed.")]
    private static partial void LogRestored(ILogger logger, ulong window, string kind);

    private void LogRestored(WindowId window, WindowKind kind) => LogRestored(this.logger, window.Value, kind.Name);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Kept the position of window {Window} of kind {Kind}.")]
    private static partial void LogKept(ILogger logger, ulong window, string kind);

    private void LogKept(WindowId window, WindowKind kind) => LogKept(this.logger, window.Value, kind.Name);
}
