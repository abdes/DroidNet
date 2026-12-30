// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Routing;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Layout;

/// <content>Logs the content of the outlets and what could not be docked or loaded.</content>
public partial class DockingWorkspaceViewModel
{
    [LoggerMessage(
    SkipEnabledCheck = true,
    Level = LogLevel.Information,
    Message = "Renderer outlet populated with ViewModel: {ViewModel}")]
    private static partial void LogRendererLoaded(ILogger logger, object viewModel);

    private void LogRendererLoaded(object viewModel)
        => LogRendererLoaded(this.logger, viewModel);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Dockable outlet `{Outlet}` populated with ViewModel: {ViewModel}")]
    private static partial void LogDockableLoaded(ILogger logger, OutletName outlet, object viewModel);

    private void LogDockableLoaded(OutletName outlet, object viewModel)
        => LogDockableLoaded(this.logger, outlet, viewModel);
}
