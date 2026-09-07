param(
    [string]$Configuration,
    [string]$Destination = "C:\Program Files\Common Files\VST3"
)

$ErrorActionPreference = "Stop"

$scriptDir = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($scriptDir)) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
}

$artifactRoot = Join-Path $scriptDir "build\plugin\MatchGEQ\MatchGEQ_artefacts"
$pluginName = "MatchGEQ.vst3"
$systemVst3Directory = "C:\Program Files\Common Files\VST3"

function ConvertTo-QuotedArgument {
    param([string]$Value)

    return '"' + $Value.Replace('"', '\"') + '"'
}

if ([string]::IsNullOrWhiteSpace($Configuration)) {
    $knownConfigurations = @("MinSizeRel", "Debug", "Release", "RelWithDebInfo")
    foreach ($candidate in $knownConfigurations) {
        $candidatePath = Join-Path $artifactRoot "$candidate\VST3\$pluginName"
        if (Test-Path $candidatePath) {
            $Configuration = $candidate
            break
        }
    }
}

if ([string]::IsNullOrWhiteSpace($Configuration)) {
    Write-Error "Build not found. Run: ninja -C build MatchGEQ_VST3"
}

$source = Join-Path $artifactRoot "$Configuration\VST3\$pluginName"
$target = Join-Path $Destination $pluginName

if (-not (Test-Path $source)) {
    Write-Error "Build not found at: $source. Run: ninja -C build MatchGEQ_VST3"
}

$destinationPath = [System.IO.Path]::GetFullPath($Destination)
$systemVst3Path = [System.IO.Path]::GetFullPath($systemVst3Directory)
if ($destinationPath.StartsWith($systemVst3Path, [System.StringComparison]::OrdinalIgnoreCase)) {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

    if (-not $isAdmin) {
        Write-Host "Installing to '$Destination' requires administrator privileges."
        Write-Host "Requesting elevation..."

        $arguments = @(
            "-NoProfile",
            "-ExecutionPolicy",
            "Bypass",
            "-File",
            (ConvertTo-QuotedArgument $PSCommandPath)
        )

        if (-not [string]::IsNullOrWhiteSpace($Configuration)) {
            $arguments += @("-Configuration", (ConvertTo-QuotedArgument $Configuration))
        }

        $arguments += @("-Destination", (ConvertTo-QuotedArgument $Destination))

        try {
            Start-Process -FilePath "powershell.exe" -ArgumentList $arguments -Verb RunAs -Wait
            exit $LASTEXITCODE
        } catch {
            Write-Error "Elevation was cancelled or failed. Details: $($_.Exception.Message)"
        }
    }
}

Write-Host "Copying VST3 from $source"
Write-Host "             to $target"

New-Item -ItemType Directory -Path $Destination -Force | Out-Null

try {
    if (Test-Path $target) {
        Remove-Item -LiteralPath $target -Recurse -Force
    }

    Copy-Item -LiteralPath $source -Destination $target -Recurse -Force
} catch {
    Write-Error "Failed to copy VST3. Run PowerShell as Administrator and close any DAW or plugin scanner using MatchGEQ.vst3. Details: $($_.Exception.Message)"
}

Write-Host "Done"
