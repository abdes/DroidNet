// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace DroidNet.Aura.Docking;

/// <content>
/// Logs of the docking host.
/// </content>
public sealed partial class AuraDockingHost
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "No window can be made for a floating dock. Its panels stay where they are.")]
    private static partial void LogWindowFailed(ILogger logger, Exception exception);

    private void LogWindowFailed(Exception exception) => LogWindowFailed(this.logger, exception);
}
