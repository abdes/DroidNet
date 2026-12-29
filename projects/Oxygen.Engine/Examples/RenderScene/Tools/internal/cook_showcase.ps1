#requires -Version 7.4
<#
.SYNOPSIS
Cooks, packages and validates the staged showcase for the engine build.

.DESCRIPTION
Runs the staged RenderScene's own cook and pak tools on every staged example,
then validates the cooked root. A build prints one line when all went well, and
otherwise one line for each warning and error. The tools' full reports are in
the staged RenderScene's .build folder.

This script stays in the source tree, with prepare_showcase.py, which makes the
stage.

.PARAMETER Stage
The folder prepare_showcase.py staged: Showcase/ beside RenderScene/.

.PARAMETER SourceProject
The examples project the stage was made from; messages name its files.
#>

[CmdletBinding(DefaultParameterSetName = 'Cook')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$Stage,
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$SourceProject,
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$ImportTool,
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$PakTool,
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$Inspector,
    [Parameter(Mandatory, ParameterSetName = 'Cook')][string]$EnginePak,

    [Parameter(Mandatory, ParameterSetName = 'Help')]
    [Alias('h')][switch]$Help
)

if ($Help) {
    Get-Help $PSCommandPath -Detailed
    return
}

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
try {
    $toolsFolder = Join-Path $Stage 'RenderScene/Tools'
    . (Join-Path $toolsFolder 'internal/ExamplesTools.ps1')

    $shared = @{ Quiet = $true; EnginePak = $EnginePak; SourceProject = $SourceProject }
    & (Join-Path $toolsFolder 'cook.ps1') -All -NoTUI -ToolPath $ImportTool @shared
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & (Join-Path $toolsFolder 'pak.ps1') -ToolPath $PakTool @shared
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $Inspector validate --quiet $ExamplesCookedRoot
    if ($LASTEXITCODE -ne 0) {
        $exitCode = $LASTEXITCODE
        Write-Host "[Showcase] FAILED while validating: exit code $exitCode" -ForegroundColor Red
        exit $exitCode
    }

    $summary = (Get-Content -LiteralPath $ExamplesPakReport -Raw | ConvertFrom-Json).summary
    $warnings = @(Get-ReportDiagnostics $ExamplesCookReport) + @(Get-ReportDiagnostics $ExamplesPakReport)
    $counts = @(
        Format-Count @(Get-ExamplesCatalog).Count 'example'
        Format-Count $summary.assets_processed 'asset'
        Format-Count $summary.resources_processed 'resource'
    )
    $result = "[Showcase] $($counts -join ', ') -> examples.pak"
    if ($warnings) { $result += " ($(Format-Count $warnings.Count 'warning'))" }
    Write-Host $result
} catch {
    # A missing tool or input: its message, without PowerShell's excerpt.
    Write-Host "[Showcase] FAILED: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
