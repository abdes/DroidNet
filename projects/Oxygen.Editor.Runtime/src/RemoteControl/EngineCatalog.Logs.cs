// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <content>Logs what the engine has told, and an engine that ended before it answered.</content>
public sealed partial class EngineCatalog
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "The engine has told its {Commands} commands and {Variables} variables.")]
    private static partial void LogLoaded(ILogger logger, int commands, int variables);

    private void LogLoaded(int commands, int variables)
        => LogLoaded(this.logger, commands, variables);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "The engine ended before it had answered: {Message}")]
    private static partial void LogEngineGone(ILogger logger, string message);

    [Conditional("DEBUG")]
    private void LogEngineGone(string message)
        => LogEngineGone(this.logger, message);
}
