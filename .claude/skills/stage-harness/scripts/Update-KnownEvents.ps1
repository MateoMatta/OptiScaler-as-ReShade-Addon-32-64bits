<#
.SYNOPSIS
  Rebuilds (or extends) references\known-events.txt, the allow-list used by Get-RunSummary.ps1 for unknown-event detection.

.DESCRIPTION
  The list is the union of:
    (a) every `event=<name>` string literal found in the sources: DEMO\ngx_dlss_demo\*.cpp|*.h (TemporalDiagnostics.cpp,
        DemoMain.cpp, NGXWrapper.cpp, ...), ROOT\OptiScaler\dllmain.cpp, AddonResourceSnapshot.h, AddonSwapchainEpochs.h;
    (b) every `event=<name>` actually emitted in the run folders passed in -RunDir (full read of results\ + run logs).
  Names are sorted; the header comment records how and when it was built. Default is MERGE (existing names are kept);
  use -Rebuild to start from scratch. Only add a name after confirming the new event is intended (a surprise event is
  exactly what Get-RunSummary is meant to flag).

.EXAMPLE
  powershell -NoProfile -File Update-KnownEvents.ps1 -Rebuild -RunDir run-20261221-040414,run-20261221-040211
.EXAMPLE
  powershell -NoProfile -File Update-KnownEvents.ps1 -RunDir run-20261222-101500   # merge a run with a deliberately new event
#>
[CmdletBinding()]
param(
    [string[]]$RunDir = @(),
    [switch]$Rebuild,
    [string]$Root = '',
    [string]$OutFile = ''
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '_RunScanner.ps1')
# powershell -File passes 'a,b' as ONE string: split it.
$RunDir = @($RunDir | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $Root) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -Root.' }
    $Root = $d
}
if (-not $OutFile) { $OutFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\known-events.txt' }
$demo = Join-Path $Root 'external\Probe-Diagnostics-ngx_dlss_demo'

$names = New-Object 'System.Collections.Generic.SortedSet[string]'
if (-not $Rebuild -and (Test-Path -LiteralPath $OutFile)) {
    foreach ($l in [System.IO.File]::ReadAllLines($OutFile)) { $t = $l.Trim(); if ($t -and -not $t.StartsWith('#')) { [void]$names.Add($t) } }
}
$srcFiles = @()
$srcFiles += Get-ChildItem -LiteralPath (Join-Path $demo 'ngx_dlss_demo') -File | Where-Object { $_.Extension -in '.cpp', '.h' }
foreach ($p in @('OptiScaler\dllmain.cpp', 'OptiScaler\AddonResourceSnapshot.h', 'OptiScaler\AddonSwapchainEpochs.h')) {
    $f = Join-Path $Root $p; if (Test-Path -LiteralPath $f) { $srcFiles += Get-Item -LiteralPath $f }
}
$fromSrc = 0
foreach ($f in $srcFiles) {
    foreach ($m in [regex]::Matches([System.IO.File]::ReadAllText($f.FullName), 'event=([A-Za-z0-9_]+)')) { if ($names.Add($m.Groups[1].Value)) { $fromSrc++ } }
}
$fromRuns = 0
foreach ($r in $RunDir) {
    $run = if (Test-Path -LiteralPath $r -PathType Container) { $r } else { Join-Path (Join-Path $Root 'harness-runs') $r }
    if (-not (Test-Path -LiteralPath $run -PathType Container)) { throw "Run not found: $r" }
    $files = @(Get-ChildItem -LiteralPath (Join-Path $run 'results') -Recurse -File -Include *.log, *.txt) +
             @('harness-stdout.log', 'harness-stderr.log', 'unified-console.log' | ForEach-Object { Join-Path $run $_ } | Where-Object { Test-Path $_ } | ForEach-Object { Get-Item $_ })
    foreach ($f in $files) {
        foreach ($k in [StageHarness.FileScan]::Scan($f.FullName, $true).Events.Keys) { if ($names.Add($k)) { $fromRuns++ } }
    }
}
$header = @(
    '# known-events.txt - allow-list of `event=<name>` tokens for Get-RunSummary.ps1 (unknown-event detection).',
    "# Generated $(Get-Date -Format 'yyyy-MM-dd HH:mm') by scripts\Update-KnownEvents.ps1 ($(if ($Rebuild) { 'rebuild' } else { 'merge' })).",
    '# Sources: every event=<name> literal in DEMO\ngx_dlss_demo\*.cpp|*.h (TemporalDiagnostics.cpp, DemoMain.cpp, NGXWrapper.cpp, ...),',
    '#          ROOT\OptiScaler\dllmain.cpp, AddonResourceSnapshot.h, AddonSwapchainEpochs.h',
    "#          + names emitted in runs: $(@($RunDir) -join ', ').",
    '# Update: add a new run with  Update-KnownEvents.ps1 -RunDir <run>  (merge), or -Rebuild to regenerate. Add a name only after',
    '#         deciding the new event is intended; an unexpected name is what triggers NEEDS_FULL_READ.',
    '# One name per line; lines starting with # are comments.'
)
$lines = @($header) + @($names)
[System.IO.File]::WriteAllText($OutFile, (($lines -join "`r`n") + "`r`n"), (New-Object System.Text.ASCIIEncoding))
Write-Output "KNOWN_EVENTS file=$OutFile total=$($names.Count) added_from_sources=$fromSrc added_from_runs=$fromRuns"
