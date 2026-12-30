// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Windows;

/// <content>Logs the places of tool windows that could not be read or written.</content>
public sealed partial class ToolWindowPlacements
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The place of the {Kind} window could not be read; it opens over its owner.")]
    private static partial void LogNotLoaded(ILogger logger, Exception exception, string kind);

    private void LogNotLoaded(Exception exception, ToolWindowKind kind)
        => LogNotLoaded(this.logger, exception, kind.Id);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The place of the {Kind} window could not be kept.")]
    private static partial void LogNotSaved(ILogger logger, Exception exception, string kind);

    private void LogNotSaved(Exception exception, ToolWindowKind kind)
        => LogNotSaved(this.logger, exception, kind.Id);
}
