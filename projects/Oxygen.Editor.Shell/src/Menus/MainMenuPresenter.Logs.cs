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
        Message = "The panel `{PanelId}` could not be shown from the View menu.")]
    private static partial void LogPanelNotShown(ILogger logger, Exception? exception, string panelId);

    private void LogPanelNotShown(string panelId, Exception? exception = null) => LogPanelNotShown(this.logger, exception, panelId);
}
