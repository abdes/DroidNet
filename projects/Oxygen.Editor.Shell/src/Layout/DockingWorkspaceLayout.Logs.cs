// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Layout;

/// <content>
///     Logs of the layout of the docks.
/// </content>
public sealed partial class DockingWorkspaceLayout
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "The routes of closed panels could not be removed.")]
    private static partial void LogRoutesNotRemoved(ILogger logger, Exception exception);

    private void LogRoutesNotRemoved(Exception exception) => LogRoutesNotRemoved(this.logger, exception);
}
