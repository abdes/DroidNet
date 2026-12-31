// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Workspace;

/// <content>Logs an initial scene or a preview that could not be opened.</content>
public partial class WorkspaceViewModel
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "Initial scene {SceneName} was selected for project {ProjectName}, but the document did not open.")]
    private static partial void LogInitialSceneNotOpened(ILogger logger, string? sceneName, string? projectName);

    private void LogInitialSceneNotOpened(AssetPath scene, string? projectName)
    {
        if (!this.logger.IsEnabled(LogLevel.Warning))
        {
            return;
        }

        var sceneName = scene.ToString();
        LogInitialSceneNotOpened(this.logger, sceneName, projectName);
    }

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "The preview or the documents of project {ProjectName} failed to open.")]
    private static partial void LogStartupFailed(ILogger logger, Exception exception, string? projectName);

    private void LogStartupFailed(Exception exception, string? projectName)
        => LogStartupFailed(this.logger, exception, projectName);
}
