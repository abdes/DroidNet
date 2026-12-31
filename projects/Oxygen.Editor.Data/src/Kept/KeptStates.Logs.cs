// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Data.Kept;

/// <content>
///     Logs of the records that are kept.
/// </content>
public sealed partial class KeptStates
{
    /// <summary>Logs a failure of a record whose owner tells nobody.</summary>
    /// <param name="key">The key of the record.</param>
    /// <param name="problem">What went wrong.</param>
    /// <param name="exception">The reason.</param>
    internal void Log(string key, KeptStateProblem problem, Exception exception)
    {
        if (problem is KeptStateProblem.NotSaved)
        {
            LogNotSaved(this.logger, exception, key);
        }
        else
        {
            LogNotRestored(this.logger, exception, key, problem);
        }
    }

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The kept state `{Key}` is not restored ({Problem}); the defaults apply.")]
    private static partial void LogNotRestored(ILogger logger, Exception exception, string key, KeptStateProblem problem);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "The kept state `{Key}` could not be saved; the next change saves it again.")]
    private static partial void LogNotSaved(ILogger logger, Exception exception, string key);
}
