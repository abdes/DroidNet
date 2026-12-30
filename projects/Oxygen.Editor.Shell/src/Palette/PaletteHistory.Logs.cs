// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Palette;

/// <content>Logs lines that could not be loaded or saved.</content>
public sealed partial class PaletteHistory
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The lines typed in the command palette could not be loaded.")]
    private static partial void LogNotLoaded(ILogger logger, Exception exception);

    private void LogNotLoaded(Exception exception)
        => LogNotLoaded(this.logger, exception);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The lines typed in the command palette could not be saved.")]
    private static partial void LogNotSaved(ILogger logger, Exception exception);

    private void LogNotSaved(Exception exception)
        => LogNotSaved(this.logger, exception);
}
