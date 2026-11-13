// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;
using Oxygen.Editor.Projects;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
///     Logging helpers for <see cref="PakBuildService"/>.
/// </summary>
public sealed partial class PakBuildService
{
    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Pak build of '{Project}' refused: libraries {Libraries} are not usable library paks.")]
    private static partial void LogRefused(ILogger logger, string project, string libraries);

    private void LogRefused(ProjectContext project, PakDependencies dependencies)
    {
        if (!this.logger.IsEnabled(LogLevel.Information))
        {
            return;
        }

        var libraries = string.Join(", ", dependencies.Refusals.Select(static refusal => $"{refusal.Library} ({refusal.Code})"));
        LogRefused(this.logger, project.Name, libraries);
    }

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Packing '{Project}' into '{Output}', content version {ContentVersion}.")]
    private static partial void LogPacking(ILogger logger, string project, string output, ushort contentVersion);

    private void LogPacking(ProjectContext project, PakBuildRequest request)
        => LogPacking(this.logger, project.Name, request.OutputPath, request.ContentVersion);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Warning,
        Message = "PakTool stopped with exit code {ExitCode} and wrote no report.")]
    private static partial void LogToolFailed(ILogger logger, int exitCode);

    private void LogToolFailed(int exitCode)
        => LogToolFailed(this.logger, exitCode);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "PakTool's build report does not describe this build.")]
    private static partial void LogReportInvalid(ILogger logger, Exception exception);

    private void LogReportInvalid(Exception exception)
        => LogReportInvalid(this.logger, exception);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Information,
        Message = "Pak build of '{Output}' ended {Status} with {Diagnostics} diagnostics.")]
    private static partial void LogBuilt(ILogger logger, string output, OperationStatus status, int diagnostics);

    private void LogBuilt(PakBuildRequest request, OperationStatus status, int diagnostics)
        => LogBuilt(this.logger, request.OutputPath, status, diagnostics);

    [LoggerMessage(
        SkipEnabledCheck = true,
        Level = LogLevel.Error,
        Message = "The pak was built, but the project could not keep its source key and content version.")]
    private static partial void LogIdentityNotSaved(ILogger logger, Exception exception);

    private void LogIdentityNotSaved(Exception exception)
        => LogIdentityNotSaved(this.logger, exception);
}
