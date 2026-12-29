#requires -Version 7.4
# Shared by RenderScene's content tools: the examples project they read, the
# output they write, the engine tool selection and the catalog of examples.
#
# The examples project (Examples/Showcase, share/oxygen/Showcase in an SDK) is an
# editor project: these tools only read it. Everything they produce stays in
# RenderScene, so they never share an output folder with the editor.

# RenderScene's root: the parent of Tools/.
$RenderSceneRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
# The examples project, beside RenderScene.
$ExamplesRoot = [IO.Path]::GetFullPath((Join-Path $RenderSceneRoot '../Showcase'))

# An installed SDK keeps the build selection beside RenderScene
# (share/oxygen/Tools); a source checkout is the engine two folders up.
$sdkSupport = Join-Path $RenderSceneRoot '../Tools/BuildSelection.ps1'
$ExamplesInstalledSdk = Test-Path -LiteralPath $sdkSupport
if ($ExamplesInstalledSdk) {
    . $sdkSupport
    $ExamplesEngineRoot = Get-OxygenSourceRoot
} else {
    $ExamplesEngineRoot = [IO.Path]::GetFullPath((Join-Path $RenderSceneRoot '../..'))
    . (Join-Path $ExamplesEngineRoot 'tools/cli/BuildSelection.ps1')
}

# What Tools/cook cooks: one cooked root, holding the Showcase mount.
$ExamplesCookedRoot = Join-Path $RenderSceneRoot '.cooked/Showcase'
# Where Tools/pak packages it.
$ExamplesPakDirectory = Join-Path $RenderSceneRoot '.build/pak'
# The tools' own reports of the last quiet cook and pak: every job, output and
# timing, which a build does not print. No SDK installs a *.report.json.
$ExamplesCookReport = Join-Path $RenderSceneRoot '.build/cook.report.json'
$ExamplesPakReport = Join-Path $ExamplesPakDirectory 'examples.pak.report.json'

# Project.oxy: the project's identity and its committed mounts.
$ExamplesProject = Get-Content -LiteralPath (Join-Path $ExamplesRoot 'Project.oxy') -Raw | ConvertFrom-Json

# The committed source mounts as absolute folders, by name, for the tools that
# take mounts on their command line (`--mount <Name>=<dir>`, a launch file's
# `source_mounts`). A developer's .mounts.json files add to them as usual.
function Get-ExamplesSourceMounts {
    $mounts = [ordered]@{}
    foreach ($mount in @($ExamplesProject.Mounts | Where-Object Kind -eq 'Source')) {
        $mounts[$mount.Name] = [IO.Path]::GetFullPath((Join-Path $ExamplesRoot $mount.Path))
    }
    return $mounts
}

function Get-ExamplesMountArguments {
    $arguments = @()
    foreach ($mount in (Get-ExamplesSourceMounts).GetEnumerator()) {
        $arguments += @('--mount', "$($mount.Key)=$($mount.Value)")
    }
    return $arguments
}

# Selects the engine tools: an explicit tool or an installed SDK is used as is;
# a source checkout builds them first, so a stale tool never runs.
function Select-ExamplesTools {
    param(
        [Parameter(Mandatory)][string[]]$Targets,
        [string[]]$Prerequisites = @(),
        [hashtable]$Overrides = @{},
        [string]$BuildTree,
        [string]$Config,
        [string]$Preset,
        [switch]$NoBuild,
        [switch]$Quiet
    )
    $explicit = @($Overrides.Values | Where-Object { $_ }).Count -gt 0
    if ($explicit -or $ExamplesInstalledSdk -or $NoBuild) {
        $tools = Resolve-OxygenExecutables -SourceRoot $ExamplesEngineRoot -Targets $Targets -BuildTree $BuildTree -Config $Config -Preset $Preset -Overrides $Overrides
    } else {
        $tools = Build-OxygenExecutables -SourceRoot $ExamplesEngineRoot -Targets $Targets -Prerequisites $Prerequisites -BuildTree $BuildTree -Config $Config -Preset $Preset
    }
    if (-not $Quiet) { Write-OxygenExecutableSelection $tools }
    return $tools
}

# The examples of Examples.json, checked against Tools/examples.schema.json.
function Get-ExamplesCatalog {
    $path = Join-Path $ExamplesRoot 'Examples.json'
    $json = Get-Content -LiteralPath $path -Raw
    if (-not (Test-Json -Json $json -SchemaFile (Join-Path $ExamplesRoot 'Tools/examples.schema.json'))) {
        throw "Examples.json does not match Tools/examples.schema.json."
    }
    return @(($json | ConvertFrom-Json).examples)
}

# The catalog entries named, tagged, or all; an unknown name throws.
function Select-Examples {
    param([string[]]$Name = @(), [string]$Tag, [switch]$All)
    $catalog = Get-ExamplesCatalog
    if ($All) { return $catalog }
    if ($Tag) {
        $tagged = @($catalog | Where-Object { $_.tags -contains $Tag })
        if ($tagged.Count -eq 0) { throw "No example has the tag '$Tag'." }
        return $tagged
    }
    foreach ($wanted in $Name) {
        $entry = $catalog | Where-Object { $_.name -ieq $wanted } | Select-Object -First 1
        if (-not $entry) { throw "No example named '$wanted' in Examples.json; run Tools/cook -List." }
        $entry
    }
}

# The manifest of an example.
function Get-ExampleManifestPath([Parameter(Mandatory)][string]$Name) {
    return Join-Path $ExamplesRoot "Manifests/$Name.import-manifest.json"
}

# Writes the warnings and errors an ImportTool cook or source analysis report
# holds: the importer reports what it left out or repaired only there.
function Write-ImportReportDiagnostics([Parameter(Mandatory)][string]$ReportPath) {
    if ((Get-Item -LiteralPath $ReportPath).Length -eq 0) { return }
    $report = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
    foreach ($job in @($report.jobs)) {
        # A cook report numbers its jobs; an analysis report names them by id,
        # and by source when a job has no id.
        $id = $job.PSObject.Properties['id']
        $name = if ($id -and $id.Value) { $id.Value }
                elseif ($job.PSObject.Properties['source_path']) { $job.source_path }
                else { "job $($job.index)" }
        foreach ($diagnostic in @($job.diagnostics | Where-Object { $_ -and $_.severity -ne 'info' })) {
            # A cook report omits an empty object path.
            $objectPath = $diagnostic.PSObject.Properties['object_path']
            $where = if ($objectPath -and $objectPath.Value) { " ($($objectPath.Value))" } else { '' }
            $line = "$name [$($diagnostic.code)] $($diagnostic.message)$where"
            if ($diagnostic.severity -eq 'error') {
                Write-Host "ERROR: $line" -ForegroundColor Red
            } else {
                Write-Warning $line
            }
        }
    }
}

# The warnings and errors in a content tool's report. ImportTool keeps them by
# job and for the whole batch; PakTool in its diagnostics, its publication
# issues and its error. A skipped job only repeats the failure it waited for.
function Get-ReportDiagnostics([Parameter(Mandatory)][string]$ReportPath) {
    if (-not (Test-Path -LiteralPath $ReportPath -PathType Leaf)) { return }
    $report = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json -AsHashtable
    if (-not $report) { return }

    $found = @(
        foreach ($entry in $report['diagnostics']) { @{ Entry = $entry; Severity = $entry['severity'] } }
        foreach ($entry in $report['publication_issues']) { @{ Entry = $entry; Severity = 'warning' } }
        if ($report['error']) { @{ Entry = $report['error']; Severity = 'error' } }
        foreach ($job in $report['jobs']) {
            foreach ($entry in $job['diagnostics']) {
                @{ Entry = $entry; Severity = $entry['severity']; Skipped = $job['status'] -eq 'skipped' }
            }
        }
    )
    foreach ($item in $found | Where-Object { $_.Severity -ne 'info' }) {
        $entry = $item.Entry
        [pscustomobject]@{
            Severity = $item.Severity
            Code     = $entry['code']
            Message  = "$($entry['message'])".Trim()
            File     = $entry['source_path'] ?? $entry['path']
            Object   = $entry['object_path']
            Skipped  = [bool]$item['Skipped']
        }
    }
}

# A count with its noun, plural unless it is one: 1 error, 2 errors.
function Format-Count([int]$Count, [string]$Noun) {
    return "$Count $Noun$($Count -eq 1 ? '' : 's')"
}

# A file as a build names it: the authored file, not its staged copy, and
# relative to the working directory when it is below it.
function Get-BuildDisplayPath([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][string]$SourceProject) {
    # A mount path (/Showcase/...) is already how the project names the file.
    if (-not [IO.Path]::IsPathFullyQualified($Path)) { return $Path.Replace('\', '/') }
    $full = [IO.Path]::GetFullPath($Path)
    $inProject = [IO.Path]::GetRelativePath($ExamplesRoot, $full)
    if (-not [IO.Path]::IsPathRooted($inProject) -and $inProject -notmatch '^\.\.([\\/]|$)') {
        $full = [IO.Path]::GetFullPath((Join-Path $SourceProject $inProject))
    }
    $relative = [IO.Path]::GetRelativePath($PWD.ProviderPath, $full)
    $shown = $relative -match '^\.\.([\\/]|$)' ? $full : $relative
    return $shown.Replace('\', '/')
}

# Runs a content tool for a build. What went wrong is printed once, one line
# each, in the form compilers use, so both are found the same way:
#   <file>: error <code>: <message>
# The tool's own lines are printed only when its report does not hold them, as
# when it stops before it writes one. The caller reads $LASTEXITCODE.
function Invoke-ExamplesBuildTool {
    param(
        [Parameter(Mandatory)]$Context,
        [Parameter(Mandatory)][string]$Target,
        [Parameter(Mandatory)][string[]]$Arguments,
        [Parameter(Mandatory)][string]$ReportPath,
        [Parameter(Mandatory)][string]$SourceProject,
        # What the tool does, for the line that says it failed (cooking).
        [Parameter(Mandatory)][string]$Activity
    )
    $SourceProject = Get-OxygenAbsolutePath $SourceProject
    $null = New-Item -ItemType Directory -Path (Split-Path -Parent $ReportPath) -Force
    # An earlier run's report must not explain this one.
    Remove-Item -LiteralPath $ReportPath -Force -ErrorAction SilentlyContinue
    $printed = @(Invoke-OxygenTool -Context $Context -Target $Target -Arguments $Arguments 2>&1 | ForEach-Object { "$_" })
    $exitCode = $LASTEXITCODE

    $diagnostics = @(Get-ReportDiagnostics $ReportPath)
    $reported = @($diagnostics | ForEach-Object { $_.Message -split '\r?\n' } | Where-Object { $_.Trim() })
    foreach ($line in $printed | Where-Object { $_.Trim() }) {
        if (-not ($reported | Where-Object { $line.Contains($_.Trim()) })) { Write-Host $line }
    }
    foreach ($diagnostic in $diagnostics | Where-Object { -not $_.Skipped }) {
        $message = $diagnostic.Message
        $origin = $Target
        if ($diagnostic.File) {
            $origin = Get-BuildDisplayPath $diagnostic.File $SourceProject
            # The line starts with the file; the message need not repeat it.
            $message = $message.Replace("$($diagnostic.File): ", '')
        }
        if ($diagnostic.Object) { $message += " ($($diagnostic.Object))" }
        $message = $message -replace '\s*\r?\n\s*', ' '
        $color = $diagnostic.Severity -eq 'error' ? 'Red' : 'Yellow'
        Write-Host "${origin}: $($diagnostic.Severity) $($diagnostic.Code): $message" -ForegroundColor $color
    }

    if ($exitCode -ne 0) {
        $errors = @($diagnostics | Where-Object { $_.Severity -eq 'error' -and -not $_.Skipped }).Count
        $skipped = @($diagnostics | Where-Object Skipped).Count
        $counts = @()
        if ($errors) { $counts += Format-Count $errors 'error' }
        if ($skipped) { $counts += "$(Format-Count $skipped 'dependent job') skipped" }
        if (-not $counts) { $counts += "exit code $exitCode" }
        Write-Host "[Showcase] FAILED while ${Activity}: $($counts -join ', ')" -ForegroundColor Red
    }
    $global:LASTEXITCODE = $exitCode
}
