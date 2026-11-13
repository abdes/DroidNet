// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using System.Text;
using System.Text.Json;
using Json.Schema;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
/// Reads PakTool's build report (<c>oxygen.pak-build-report.schema.json</c>, as the installed engine SDK ships it): whether
/// the pak was published, the builder's diagnostics, the command's own <c>error</c> and the failed rollback steps of its
/// <c>publication_issues</c>, each with PakTool's code.
/// </summary>
internal static class PakBuildReportReader
{
    // The optional fields of a diagnostic that locate it in the pak.
    private static readonly string[] DetailFields = ["asset_key", "resource_kind", "table_name", "offset"];

    private static readonly Lazy<JsonSchema> Schema = new(static () =>
    {
        using var stream = typeof(PakBuildReportReader).Assembly.GetManifestResourceStream("oxygen.pak-build-report.schema.json")
            ?? throw new InvalidOperationException("The pak build report schema is missing.");
        using var reader = new StreamReader(stream);
        return JsonSchema.FromText(reader.ReadToEnd());
    });

    /// <summary>Reads the report of one build.</summary>
    /// <param name="json">The report document.</param>
    /// <param name="request">The build the report must describe.</param>
    /// <param name="exitCode">PakTool's exit code, which the report records.</param>
    /// <param name="operationId">The pak run the diagnostics belong to.</param>
    /// <returns>What the report says.</returns>
    /// <exception cref="InvalidDataException">The report does not match its schema or this build.</exception>
    public static PakToolOutcome Read(string json, PakBuildRequest request, int exitCode, Guid operationId)
    {
        using var document = JsonDocument.Parse(json);
        var root = document.RootElement;
        var pak = root.TryGetProperty("artifacts", out var artifacts) ? artifacts.GetProperty("pak") : default;
        var describesThisBuild = Schema.Value.Evaluate(root).IsValid
            && string.Equals(root.GetProperty("command").GetString(), "build", StringComparison.Ordinal)
            && root.GetProperty("exit_code").GetInt32() == exitCode
            && FileSystemPath.From(pak.GetProperty("final_path").GetString()!) == FileSystemPath.From(request.OutputPath);
        if (!describesThisBuild)
        {
            throw new InvalidDataException("The PakTool build report does not match its schema or this build.");
        }

        var diagnostics = new List<DiagnosticRecord>();
        foreach (var diagnostic in root.GetProperty("diagnostics").EnumerateArray())
        {
            diagnostics.Add(ReadDiagnostic(diagnostic, operationId));
        }

        if (root.GetProperty("error") is { ValueKind: JsonValueKind.Object } error)
        {
            diagnostics.Add(new DiagnosticRecord
            {
                OperationId = operationId,
                Domain = FailureDomain.ContentPipeline,
                Severity = DiagnosticSeverity.Error,
                Code = error.GetProperty("code").GetString()!,
                Message = error.GetProperty("message").GetString()!,
                AffectedPath = error.GetProperty("path").GetString(),
            });
        }

        foreach (var issue in root.GetProperty("publication_issues").EnumerateArray())
        {
            diagnostics.Add(new DiagnosticRecord
            {
                OperationId = operationId,
                Domain = FailureDomain.ContentPipeline,
                Severity = DiagnosticSeverity.Error,
                Code = issue.GetProperty("code").GetString()!,
                Message = issue.GetProperty("message").GetString()!,
            });
        }

        var summary = root.GetProperty("summary");
        var published = root.GetProperty("success").GetBoolean() && pak.GetProperty("published").GetBoolean();
        return new PakToolOutcome(
            published,
            diagnostics,
            new PakBuildSummary(
                summary.GetProperty("assets_processed").GetInt64(),
                summary.GetProperty("resources_processed").GetInt64(),
                pak.GetProperty("size_bytes") is { ValueKind: JsonValueKind.Number } size ? size.GetInt64() : null,
                [.. root.GetProperty("request").GetProperty("dependency_paks").EnumerateArray().Select(static path => path.GetString()!)]));
    }

    private static DiagnosticRecord ReadDiagnostic(JsonElement diagnostic, Guid operationId)
    {
        var details = new StringBuilder().Append(CultureInfo.InvariantCulture, $"phase {diagnostic.GetProperty("phase").GetString()}");
        foreach (var field in DetailFields)
        {
            if (diagnostic.TryGetProperty(field, out var value))
            {
                _ = details.Append(CultureInfo.InvariantCulture, $", {field} {value}");
            }
        }

        return new DiagnosticRecord
        {
            OperationId = operationId,
            Domain = FailureDomain.ContentPipeline,
            Severity = diagnostic.GetProperty("severity").GetString() switch
            {
                "error" => DiagnosticSeverity.Error,
                "warning" => DiagnosticSeverity.Warning,
                _ => DiagnosticSeverity.Info,
            },
            Code = diagnostic.GetProperty("code").GetString()!,
            Message = diagnostic.GetProperty("message").GetString()!,
            TechnicalMessage = details.ToString(),
            AffectedPath = diagnostic.TryGetProperty("path", out var path) ? path.GetString() : null,
        };
    }
}
