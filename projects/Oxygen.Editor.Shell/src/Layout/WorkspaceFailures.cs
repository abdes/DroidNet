// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>Tells people what failed with the panels of a workspace.</summary>
internal static class WorkspaceFailures
{
    /// <summary>Publishes a failure.</summary>
    /// <param name="operationResults">Where it is published.</param>
    /// <param name="kind">What was done.</param>
    /// <param name="severity">How bad it is.</param>
    /// <param name="code">The code of the diagnostic.</param>
    /// <param name="title">What failed.</param>
    /// <param name="message">What that means.</param>
    /// <param name="failure">The cause.</param>
    public static void Publish(
        IOperationResultPublisher operationResults,
        string kind,
        DiagnosticSeverity severity,
        string code,
        string title,
        string message,
        Exception failure)
    {
        var operationId = Guid.NewGuid();
        operationResults.Publish(new OperationResult
        {
            OperationId = operationId,
            OperationKind = kind,
            Status = severity is DiagnosticSeverity.Error ? OperationStatus.Failed : OperationStatus.SucceededWithWarnings,
            Severity = severity,
            Title = title,
            Message = message,
            CompletedAt = DateTimeOffset.UtcNow,
            Diagnostics =
            [
                new DiagnosticRecord
                {
                    OperationId = operationId,
                    Domain = FailureDomain.WorkspaceActivation,
                    Severity = severity,
                    Code = code,
                    Message = message,
                    TechnicalMessage = failure.Message,
                    ExceptionType = failure.GetType().FullName,
                },
            ],
        });
    }
}
