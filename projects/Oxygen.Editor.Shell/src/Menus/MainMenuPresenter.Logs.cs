// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Menus;

/// <content>
///     Logs of the main menu.
/// </content>
public sealed partial class MainMenuPresenter
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "`{Item}` of the View menu could not be done.")]
    private static partial void LogItemFailed(ILogger logger, Exception? exception, string item);

    private void LogItemFailed(string item, Exception? exception = null) => LogItemFailed(this.logger, exception, item);
}
