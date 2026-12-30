// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace DroidNet.Aura.Docking;

/// <content>
/// Logs of the tabs of a dock.
/// </content>
internal sealed partial class DockTabs
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "There is no picture of the panel that may be dragged.")]
    private static partial void LogPictureFailed(ILogger logger, Exception exception);

    [Conditional("DEBUG")]
    private void LogPictureFailed(Exception exception) => LogPictureFailed(this.logger, exception);
}
