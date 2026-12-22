# SPDX-License-Identifier: MIT
<#
.SYNOPSIS
Build a DroidNet project or generated solution with x64 Visual Studio tools.
.DESCRIPTION
Several Visual Studio installations can coexist, and changing from one to another
rebuilds all the C++. This script uses the one that made the last build of the
repository's C++ projects, whatever shell it runs in. Without such a build it uses
the one the shell was opened for, then the latest one installed.
.PARAMETER VisualStudio
The installation to use instead: its edition, such as Community, or its folder.
.PARAMETER Arguments
More arguments for MSBuild, such as '/t:Pack' or '/p:RunAnalyzersDuringBuild=true'.
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$Solution,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [ValidateSet('quiet', 'minimal', 'normal', 'detailed', 'diagnostic')][string]$Verbosity = 'minimal',
    [string]$VisualStudio,
    [string[]]$Arguments = @()
)

$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) {
    throw 'DroidNet requires a 64-bit PowerShell build host. 32-bit build hosts are not permitted.'
}
if ($env:OS -ne 'Windows_NT') {
    throw 'This wrapper requires Visual Studio on Windows.'
}

function Find-VisualStudio([string[]]$Query) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) {
        throw 'Visual Studio discovery is unavailable. Initialize an x64 VS developer shell.'
    }
    & $vswhere -prerelease -products '*' -requires Microsoft.Component.MSBuild -property installationPath @Query
}

# The compiler's log of the last C++ build names the headers it read, and so the installation it belongs to.
function Get-LastVisualStudio {
    $logs = Join-Path (Split-Path $PSScriptRoot -Parent) 'artifacts\obj\*\*\*.tlog\CL.read.1.tlog'
    $last = Get-ChildItem -Path $logs -ErrorAction Ignore | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($last) {
        $match = Select-String -LiteralPath $last.FullName -Pattern '[A-Z]:\\[^|]*?\\Microsoft Visual Studio\\\d+\\\w+' | Select-Object -First 1
        if ($match -and (Test-Path -LiteralPath $match.Matches[0].Value)) {
            # The log is in capitals: prefer the installation's own spelling.
            $path = $match.Matches[0].Value
            $installed = Find-VisualStudio '-all' | Where-Object { $_ -eq $path } | Select-Object -First 1
            return $installed ? $installed : $path
        }
    }
}

if ($VisualStudio) {
    $reason = 'requested'
    $installation = if (Test-Path -LiteralPath $VisualStudio) { $VisualStudio } else {
        Find-VisualStudio '-all' | Where-Object { (Split-Path $_ -Leaf) -eq $VisualStudio } | Select-Object -First 1
    }
    if (-not $installation) { throw "Visual Studio '$VisualStudio' is not installed." }
} elseif ($installation = Get-LastVisualStudio) {
    $reason = 'made the last C++ build'
} elseif ($installation = $env:VSINSTALLDIR) {
    $reason = 'from this shell'
} else {
    $reason = 'latest installed'
    $installation = Find-VisualStudio '-latest'
    if ($LASTEXITCODE -ne 0 -or -not $installation) {
        throw 'Visual Studio with 64-bit MSBuild is required.'
    }
}
Write-Host "Visual Studio: $installation ($reason)"
$msbuild = Join-Path $installation 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (-not (Test-Path -LiteralPath $msbuild)) {
    throw "64-bit MSBuild was not found at '$msbuild'. There is no 32-bit fallback."
}
if ($PSCmdlet.ShouldProcess($Solution, "Build with $msbuild (Platform=x64, PreferredToolArchitecture=x64)$($Arguments ? " $Arguments" : '')")) {
    Push-Location (Split-Path $PSScriptRoot -Parent)
    try {
        & $msbuild $Solution /restore /m /nologo "/v:$Verbosity" "/p:Configuration=$Configuration" /p:Platform=x64 /p:PreferredToolArchitecture=x64 @Arguments
        $buildExitCode = $LASTEXITCODE
    } finally {
        Pop-Location
    }
    exit $buildExitCode
}
