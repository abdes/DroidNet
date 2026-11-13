// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>
///     Logging helpers for <see cref="BuildPakWorkflow"/>.
/// </summary>
public sealed partial class BuildPakWorkflow
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The pak output remembered on this machine could not be read; the dialog starts from the default output.")]
    private static partial void LogOutputNotRead(ILogger logger, Exception exception);

    private void LogOutputNotRead(Exception exception)
        => LogOutputNotRead(this.logger, exception);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The pak output could not be remembered on this machine; the next build starts from the default output.")]
    private static partial void LogOutputNotSaved(ILogger logger, Exception exception);

    private void LogOutputNotSaved(Exception exception)
        => LogOutputNotSaved(this.logger, exception);
}
