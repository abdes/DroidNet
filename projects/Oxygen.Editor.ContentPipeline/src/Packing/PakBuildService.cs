// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentPipeline.Cooking;
using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>
/// Builds the open project's pak with PakTool. The mount table is checked first, so a refusal never starts a cook; the
/// project is then cooked, since a pak of a stale cook would ship old content silently; the pak run then packs the
/// published cooked roots of the project's own source mounts, holding that publication while PakTool reads it, and reads
/// PakTool's report.
/// </summary>
public sealed partial class PakBuildService : IPakBuildService
{
    private const string OutputFolder = "paks";

    private readonly IProjectSession session;
    private readonly IContentCookCoordinator coordinator;
    private readonly IContentPipelineService pipeline;
    private readonly ICookPublicationReader publication;
    private readonly IEngineContentPak engineContent;
    private readonly IEngineContentPipelineToolLocator tools;
    private readonly IContentPipelineProcessRunner runner;
    private readonly IProjectManagerService projects;
    private readonly ILogger logger;

    /// <summary>Initializes a new instance of the <see cref="PakBuildService"/> class.</summary>
    /// <param name="session">The open project.</param>
    /// <param name="coordinator">Runs the pak as a run of the Cooking panel, under the project writer.</param>
    /// <param name="pipeline">Cooks the project before it is packed.</param>
    /// <param name="publication">Holds the published cooked roots while PakTool reads them.</param>
    /// <param name="engineContent">The engine content pak, the lowest dependency of every pak.</param>
    /// <param name="tools">Locates PakTool.</param>
    /// <param name="runner">Runs PakTool.</param>
    /// <param name="projects">Saves the identity the project keeps.</param>
    /// <param name="logger">The logger.</param>
    public PakBuildService(
        IProjectSession session,
        IContentCookCoordinator coordinator,
        IContentPipelineService pipeline,
        ICookPublicationReader publication,
        IEngineContentPak engineContent,
        IEngineContentPipelineToolLocator tools,
        IContentPipelineProcessRunner runner,
        IProjectManagerService projects,
        ILogger<PakBuildService>? logger = null)
    {
        this.session = session;
        this.coordinator = coordinator;
        this.pipeline = pipeline;
        this.publication = publication;
        this.engineContent = engineContent;
        this.tools = tools;
        this.runner = runner;
        this.projects = projects;
        this.logger = (ILogger?)logger ?? NullLogger.Instance;
    }

    /// <inheritdoc />
    public PakDependencies Check(ProjectContext project) => PakDependencyCheck.Check(project, this.engineContent.Path);

    /// <inheritdoc />
    public PakBuildRequest GetDefaultRequest(ProjectContext project, ProjectSettings settings)
    {
        ArgumentNullException.ThrowIfNull(project);
        ArgumentNullException.ThrowIfNull(settings);
        var output = ProjectOutputFolders.BuildPath(project.ProjectRoot.FullPath, OutputFolder, project.Name + ".pak");
        var version = settings.Pak is { } last ? (ushort)Math.Min(last.ContentVersion + 1, ushort.MaxValue) : (ushort)1;
        return new PakBuildRequest(output, version);
    }

    /// <inheritdoc />
    public async Task<PakBuildResult> BuildAsync(PakBuildRequest request, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(request);
        var project = this.session.Context;
        var dependencies = this.Check(project);
        if (dependencies.IsRefused)
        {
            var operationId = Guid.NewGuid();
            this.LogRefused(project, dependencies);
            return new PakBuildResult(operationId, OperationStatus.Failed, Refusals(operationId, dependencies));
        }

        var cook = await this.pipeline.CookProjectAsync(cancellationToken).ConfigureAwait(true);
        if (cook.Status is OperationStatus.Failed or OperationStatus.Cancelled)
        {
            return new PakBuildResult(cook.OperationId, cook.Status, [CookFailed(cook)]) { Cook = cook };
        }

        var result = await this.coordinator.RunCookAsync(
            new CookRunRequest(CookTargetKind.Pak, ScopeUri: null) { Pak = request },
            (operation, token) => this.PackAsync(operation, request, token),
            cancellationToken).ConfigureAwait(true);
        result = result with { Cook = cook };
        return result.Identity is { } identity ? await this.KeepIdentityAsync(project, result, identity).ConfigureAwait(true) : result;
    }

    private static IReadOnlyList<DiagnosticRecord> Refusals(Guid operationId, PakDependencies dependencies)
        => [.. dependencies.Refusals.Select(refusal => new DiagnosticRecord
        {
            OperationId = operationId,
            Domain = FailureDomain.AssetMount,
            Severity = DiagnosticSeverity.Error,
            Code = refusal.Code,
            Message = refusal.Message,
            AffectedPath = refusal.Location?.FullPath,
        })];

    private static DiagnosticRecord CookFailed(ContentCookResult cook) => new()
    {
        OperationId = cook.OperationId,
        Domain = FailureDomain.ContentPipeline,
        Severity = DiagnosticSeverity.Error,
        Code = PakBuildDiagnosticCodes.CookFailed,
        Message = cook.Status == OperationStatus.Cancelled
            ? "The cook before packing was cancelled, so nothing was packed."
            : "The cook before packing failed, so nothing was packed. Its run in the Cooking panel lists why.",
    };

    private static DiagnosticRecord Failure(Guid operationId, string code, string message, string? technical = null) => new()
    {
        OperationId = operationId,
        Domain = FailureDomain.ContentPipeline,
        Severity = DiagnosticSeverity.Error,
        Code = code,
        Message = message,
        TechnicalMessage = technical,
    };

    // PakTool writes no report when it refuses its command line (exit 1) or its inputs before the output paths are known
    // (exit 2): its standard error then says why.
    private static DiagnosticRecord ToolFailed(Guid operationId, ContentPipelineProcessResult process)
    {
        var reason = process.StandardError.Trim();
        var message = reason.Length == 0
            ? string.Create(CultureInfo.InvariantCulture, $"PakTool stopped with exit code {process.ExitCode} before building, and wrote no report.")
            : string.Create(CultureInfo.InvariantCulture, $"PakTool stopped with exit code {process.ExitCode} before building: {reason}");
        var output = process.StandardOutput.Trim();
        return Failure(operationId, PakBuildDiagnosticCodes.ToolFailed, message, output.Length > 0 ? output : null);
    }

    private static void ReportSummary(PakBuildRequest request, PakBuildSummary summary)
    {
        CookRunContext.Report(new(Message: "PakTool build"));
        CookRunContext.Report(new(Message: $"  out        {request.OutputPath}"));
        CookRunContext.Report(new(Message: string.Create(CultureInfo.InvariantCulture, $"  version    {request.ContentVersion}")));
        CookRunContext.Report(new(Message: string.Create(CultureInfo.InvariantCulture, $"  assets     {summary.AssetsProcessed:N0}")));
        CookRunContext.Report(new(Message: string.Create(CultureInfo.InvariantCulture, $"  resources  {summary.ResourcesProcessed:N0}")));
        if (summary.SizeBytes is { } size)
        {
            CookRunContext.Report(new(Message: $"  size       {FormatSize(size)}"));
        }

        foreach (var (dependency, index) in summary.DependencyPaks.Select(static (path, index) => (path, index)))
        {
            CookRunContext.Report(new(Message: $"  {(index == 0 ? "depends on" : "          ")} {dependency}"));
        }
    }

    private static string FormatSize(long bytes)
    {
        string[] units = ["bytes", "KB", "MB", "GB", "TB"];
        var value = (double)bytes;
        var unit = 0;
        while (value >= 1024 && unit < units.Length - 1)
        {
            value /= 1024;
            unit++;
        }

        return unit == 0
            ? string.Create(CultureInfo.InvariantCulture, $"{bytes:N0} bytes")
            : string.Create(CultureInfo.InvariantCulture, $"{value:0.#} {units[unit]}");
    }

    private static OperationStatus StatusOf(bool published, IReadOnlyList<DiagnosticRecord> diagnostics)
        => !published || diagnostics.Any(static issue => issue.Severity >= DiagnosticSeverity.Error) ? OperationStatus.Failed
            : diagnostics.Any(static issue => issue.Severity == DiagnosticSeverity.Warning) ? OperationStatus.SucceededWithWarnings
            : OperationStatus.Succeeded;

    private async Task<PakBuildResult> PackAsync(ContentCookOperation operation, PakBuildRequest request, CancellationToken token)
    {
        var project = operation.Project;
        var operationId = operation.OperationId;

        // The table may have changed since the request was checked.
        var dependencies = this.Check(project);
        if (dependencies.IsRefused)
        {
            this.LogRefused(project, dependencies);
            return new PakBuildResult(operationId, OperationStatus.Failed, Refusals(operationId, dependencies));
        }

        using var lease = await this.publication.AcquireReadAsync(project, token).ConfigureAwait(false);

        // The pak holds the project's own content. A shared source mount is another library's content: PakTool names any
        // reference into it, which that library's own pak provides.
        var roots = project.SourceMounts.Where(static mount => mount.Role == MountRole.Own)
            .Select(mount => lease.ProjectRoots.GetValueOrDefault(mount.Name)).OfType<FileSystemPath>().ToArray();
        if (roots.Length == 0)
        {
            return new PakBuildResult(operationId, OperationStatus.Failed, [Failure(operationId, PakBuildDiagnosticCodes.NothingCooked, "The project has no cooked content to pack. Cook it, then build the pak.")]);
        }

        var files = project.FileSystem;
        var sourceKey = this.session.Settings.Pak?.SourceKey ?? Guid.CreateVersion7();
        var operationFolder = ProjectOutputFolders.BuildPath(project.ProjectRoot.FullPath, OutputFolder, operationId.ToString("N"));
        var reportPath = Path.Combine(operationFolder, "report.json");
        var mountsPath = Path.Combine(operationFolder, "mounts.json");
        _ = files.Directory.CreateDirectory(operationFolder);
        _ = files.Directory.CreateDirectory(Path.GetDirectoryName(request.OutputPath)!);
        try
        {
            await files.File.WriteAllTextAsync(mountsPath, ContentImportMountsFile.OfSourceMounts(project).ToJson(), token).ConfigureAwait(false);
            var arguments = PakToolCommandLine.Build(request, sourceKey, roots, dependencies.Paks, mountsPath, reportPath);
            CookRunContext.Report(new(Message: "Packing the cooked content with PakTool.", State: CookRunState.Cooking));
            this.LogPacking(project, request);
            ContentPipelineProcessResult process;
            try
            {
                process = await this.runner.RunAsync(new ContentPipelineProcessRequest(this.tools.GetPakToolPath(), arguments, project.ProjectRoot.FullPath), token).ConfigureAwait(false);
            }
            catch (ContentPipelineTerminationException failure)
            {
                // PakTool still reads the published roots until it stops; the lease holds them until then.
                await failure.DrainCompletion.ConfigureAwait(false);
                throw;
            }

            var result = this.ReadOutcome(operationId, request, process, reportPath, files);
            return result.IsPublished ? result with { Identity = new PakIdentity(sourceKey, request.ContentVersion) } : result;
        }
        finally
        {
            files.Directory.Delete(operationFolder, recursive: true);
        }
    }

    private PakBuildResult ReadOutcome(Guid operationId, PakBuildRequest request, ContentPipelineProcessResult process, string reportPath, System.IO.Abstractions.IFileSystem files)
    {
        if (!files.File.Exists(reportPath))
        {
            this.LogToolFailed(process.ExitCode);
            return new PakBuildResult(operationId, OperationStatus.Failed, [ToolFailed(operationId, process)]);
        }

        PakToolOutcome report;
        try
        {
            report = PakBuildReportReader.Read(files.File.ReadAllText(reportPath), request, process.ExitCode, operationId);
        }
        catch (Exception ex) when (ex is InvalidDataException or System.Text.Json.JsonException)
        {
            this.LogReportInvalid(ex);
            return new PakBuildResult(operationId, OperationStatus.Failed, [Failure(operationId, PakBuildDiagnosticCodes.ReportInvalid, "PakTool's build report does not describe this build, so its outcome is unknown.", ex.Message)]);
        }

        if (report.Published)
        {
            ReportSummary(request, report.Summary);
        }

        var status = StatusOf(report.Published, report.Diagnostics);
        this.LogBuilt(request, status, report.Diagnostics.Count);
        return new PakBuildResult(operationId, status, report.Diagnostics)
        {
            Summary = report.Summary,
            Pak = report.Published ? FileSystemPath.From(request.OutputPath) : null,
        };
    }

    // The project keeps the source key its first build created and the version it just built, saved with the project.
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "The pak is published; a failure to save the project's identity is reported with the result.")]
    private async Task<PakBuildResult> KeepIdentityAsync(ProjectContext project, PakBuildResult result, PakIdentity identity)
    {
        if (this.session.Context.ProjectId != project.ProjectId || this.session.Settings.Pak == identity)
        {
            return result;
        }

        var settings = this.session.Settings with { Pak = identity };
        try
        {
            await this.projects.SaveProjectSettingsAsync(project.ProjectRoot.FullPath, settings, this.session.Lifetime).ConfigureAwait(true);
            this.session.UpdateSettings(settings);
            return result;
        }
        catch (Exception ex)
        {
            this.LogIdentityNotSaved(ex);
            var warning = Failure(result.OperationId, PakBuildDiagnosticCodes.IdentityNotSaved, "The pak was built, but the project could not keep its source key and content version; the next build may use another source key.", ex.Message) with
            {
                Severity = DiagnosticSeverity.Warning,
            };
            return result with { Status = OperationStatus.SucceededWithWarnings, Diagnostics = [.. result.Diagnostics, warning] };
        }
    }
}
