// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Desktop;

/// <summary>
/// Logging helpers for <see cref="CodeEditorService"/>.
/// </summary>
public sealed partial class CodeEditorService
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Opened `{Path}` in the code editor: {Program}")]
    private static partial void LogEditorStarted(ILogger logger, string path, string program);

    private void LogEditorStarted(string path, ProcessStartInfo start)
    {
        if (!this.logger.IsEnabled(LogLevel.Information))
        {
            return;
        }

        var program = start.FileName;
        LogEditorStarted(this.logger, path, program);
    }
}
