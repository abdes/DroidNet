// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
/// The codes the editor's pak build reports itself. What PakTool finds keeps PakTool's own codes, such as
/// <c>pak.plan.asset_reference_missing</c>; a library that is not usable keeps its mount finding's code.
/// </summary>
public static class PakBuildDiagnosticCodes
{
    /// <summary>A library is bound to a loose cooked root or a library project's <c>.cooked</c> folder, not a pak.</summary>
    public const string DependencyNotPak = "pak.dependency_not_pak";

    /// <summary>The cook that runs before packing failed or was cancelled, so nothing was packed.</summary>
    public const string CookFailed = "pak.build.cook_failed";

    /// <summary>The project has no published cooked content to pack.</summary>
    public const string NothingCooked = "pak.build.nothing_cooked";

    /// <summary>PakTool ended without a report: it refused its command line or its inputs before building.</summary>
    public const string ToolFailed = "pak.build.tool_failed";

    /// <summary>PakTool's report does not match its schema or this build.</summary>
    public const string ReportInvalid = "pak.build.report_invalid";

    /// <summary>The pak was published, but the project could not keep its source key and content version.</summary>
    public const string IdentityNotSaved = "pak.build.identity_not_saved";
}
