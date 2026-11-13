// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using Oxygen.Managed.Assets.Testing;

namespace Oxygen.Editor.ContentPipeline.Testing;

/// <summary>Writes PakTool build reports (<c>oxygen.pak-build-report.schema.json</c>) for tests that fake PakTool.</summary>
public static class PakToolReports
{
    private static readonly JsonSerializerOptions Options = new() { WriteIndented = true };

    /// <summary>Writes a report.</summary>
    /// <param name="report">What the report says.</param>
    /// <returns>The report document.</returns>
    public static string Write(PakToolReport report)
    {
        ArgumentNullException.ThrowIfNull(report);
        var succeeded = report.ExitCode == 0;
        var errors = report.Diagnostics.Count(static diagnostic => string.Equals(diagnostic.Severity, "error", StringComparison.Ordinal));
        var catalog = Path.ChangeExtension(report.OutputPath, ".catalog.json");
        return JsonSerializer.Serialize(
            new Dictionary<string, object?>(StringComparer.Ordinal)
            {
                ["schema_version"] = EngineSchemaVersions.PakBuildReport,
                ["tool_name"] = "Oxygen.Cooker.PakTool",
                ["tool_version"] = "1.0",
                ["command"] = report.Command,
                ["command_line"] = $"Oxygen.Cooker.PakTool {report.Command}",
                ["request"] = new Dictionary<string, object?>(StringComparer.Ordinal)
                {
                    ["mode"] = string.Equals(report.Command, "patch", StringComparison.Ordinal) ? "patch" : "full",
                    ["source_key"] = "018f8f8f-1234-7abc-8def-0123456789ab",
                    ["content_version"] = report.ContentVersion,
                    ["sources"] = Array.Empty<object>(),
                    ["base_paks"] = Array.Empty<string>(),
                    ["dependency_paks"] = report.DependencyPaks,
                    ["options"] = new { compute_crc32 = true, fail_on_warnings = false, emit_manifest_in_full = false },
                    ["source_mounts"] = new Dictionary<string, string>(StringComparer.Ordinal),
                },
                ["artifacts"] = new
                {
                    pak = new { final_path = report.OutputPath, staged_path = (string?)null, published = succeeded, size_bytes = succeeded ? report.SizeBytes : null, crc32 = (long?)null },
                    catalog = new { final_path = catalog, staged_path = (string?)null, published = succeeded, catalog_digest = succeeded ? new string('0', 64) : null },
                    manifest = new { requested = false, emitted = false, final_path = (string?)null, staged_path = (string?)null, published = false },
                    report = new { final_path = Path.ChangeExtension(report.OutputPath, ".report.json") },
                },
                ["summary"] = new
                {
                    diagnostics_info = report.Diagnostics.Count(static diagnostic => string.Equals(diagnostic.Severity, "info", StringComparison.Ordinal)),
                    diagnostics_warning = report.Diagnostics.Count(static diagnostic => string.Equals(diagnostic.Severity, "warning", StringComparison.Ordinal)),
                    diagnostics_error = errors,
                    assets_processed = report.Assets,
                    resources_processed = 0,
                    patch_created = 0,
                    patch_replaced = 0,
                    patch_deleted = 0,
                    patch_unchanged = 0,
                    patch_deleted_textures = 0,
                    crc_computed = true,
                },
                ["telemetry"] = new { time_ms_planning = 1.0, time_ms_writing = 1.0, time_ms_manifest = (double?)null, time_ms_publish = 1.0, time_ms_total = 3.0 },
                ["diagnostics"] = report.Diagnostics.Select(static diagnostic => Diagnostic(diagnostic)),
                ["publication_issues"] = report.PublicationIssues.Select(static issue => new { code = issue.Code, message = issue.Message }),
                ["error"] = report.Error is { } error ? new { code = error.Code, message = error.Message, path = error.Path } : null,
                ["exit_code"] = report.ExitCode,
                ["success"] = succeeded,
            },
            Options);
    }

    private static Dictionary<string, object> Diagnostic(PakToolDiagnostic diagnostic)
    {
        var fields = new Dictionary<string, object>(StringComparer.Ordinal)
        {
            ["severity"] = diagnostic.Severity,
            ["phase"] = diagnostic.Phase,
            ["code"] = diagnostic.Code,
            ["message"] = diagnostic.Message,
        };
        if (diagnostic.Path is { } path)
        {
            fields["path"] = path;
        }

        return fields;
    }
}
