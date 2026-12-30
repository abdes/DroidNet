// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <content>Logs requests, their failures and the end of the connection.</content>
public sealed partial class RemoteControlClient
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Request {Id}: {Method}.")]
    private static partial void LogRequest(ILogger logger, string method, long id);

    [System.Diagnostics.Conditional("DEBUG")]
    private void LogRequest(string method, long id) => LogRequest(this.logger, method, id);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Debug,
        Message = "Request {Id} failed with code {Code}: {Message}")]
    private static partial void LogRequestFailed(ILogger logger, long id, int code, string message);

    [System.Diagnostics.Conditional("DEBUG")]
    private void LogRequestFailed(long id, int code, string message)
        => LogRequestFailed(this.logger, id, code, message);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "A message of remote control could not be handled.")]
    private static partial void LogMessageFailed(ILogger logger, Exception exception);

    private void LogMessageFailed(Exception exception)
        => LogMessageFailed(this.logger, exception);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "The remote control connection closed.")]
    private static partial void LogDisconnected(ILogger logger);

    private void LogDisconnected()
        => LogDisconnected(this.logger);
}
