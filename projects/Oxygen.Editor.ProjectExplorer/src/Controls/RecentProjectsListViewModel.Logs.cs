// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.ProjectExplorer.Controls;

/// <summary>
///     Logging methods for the <see cref="RecentProjectsListViewModel"/> class.
/// </summary>
internal partial class RecentProjectsListViewModel
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Initialized: ItemsView.Source.Hash={SourceHash}")]
    private static partial void LogInitialized(ILogger logger, int? sourceHash);

    [Conditional("DEBUG")]
    private void LogInitialized(int? sourceHash)
        => LogInitialized(this.logger, sourceHash);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Activating project: {ProjectName}")]
    private static partial void LogActivatingProject(ILogger logger, string projectName);

    [Conditional("DEBUG")]
    private void LogActivatingProject(string projectName)
        => LogActivatingProject(this.logger, projectName);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Ordering {ItemCount} projects by {Order}, descending={IsDescending}")]
    private static partial void LogOrder(ILogger logger, RecentProjectsOrder order, bool isDescending, int itemCount);

    [Conditional("DEBUG")]
    private void LogOrder(RecentProjectsOrder order, bool isDescending, int itemCount)
        => LogOrder(this.logger, order, isDescending, itemCount);
}
