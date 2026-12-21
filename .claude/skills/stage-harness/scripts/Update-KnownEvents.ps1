<#
.SYNOPSIS
  Regenerates references\known-events.txt (the allow-list used by Get-RunSummary.ps1) FROM references\events-schema.json.

.DESCRIPTION
  The schema (events-schema.json) is the single source of truth; this script only writes its event names into known-events.txt
  with the same file format as before (header comments + one sorted name per line), so Get-RunSummary.ps1 is unchanged.
  Before regenerating it can extend the schema (it calls Update-EventsSchema.ps1, MERGE mode, never a rebuild):
    -FromSources   add events/keys found in the C++ sources (names and printf-format fields)
    -RunDir <run>  learn events/fields from the given run folders (full read)
  Only add a name after confirming the new event is intended (a surprise event is exactly what Get-RunSummary flags).
  -Rebuild is accepted for compatibility: it has no extra effect (the file is always rebuilt from the schema).

.EXAMPLE
  powershell -NoProfile -File Update-KnownEvents.ps1                                  # just regenerate from the schema
.EXAMPLE
  powershell -NoProfile -File Update-KnownEvents.ps1 -FromSources -RunDir run-20261222-101500
#>
[CmdletBinding()]
param(
    [string[]]$RunDir = @(),
    [switch]$FromSources,
    [switch]$Rebuild,
    [string]$Root = '',
    [string]$OutFile = ''
)
$ErrorActionPreference = 'Stop'
$RunDir = @($RunDir | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$schemaFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\events-schema.json'
if (-not $OutFile) { $OutFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\known-events.txt' }
if ($FromSources -or $RunDir.Count) {
    $a = @{ SchemaFile = $schemaFile }
    if ($Root) { $a['Root'] = $Root }
    if ($FromSources) { $a['FromSources'] = $true }
    if ($RunDir.Count) { $a['FromRuns'] = $RunDir }
    & (Join-Path $PSScriptRoot 'Update-EventsSchema.ps1') @a
}
if (-not (Test-Path -LiteralPath $schemaFile)) { throw "events-schema.json missing: $schemaFile (run Update-EventsSchema.ps1 -FromSources -FromRuns <runs>)" }
$j = [System.IO.File]::ReadAllText($schemaFile) | ConvertFrom-Json
$names = @($j.events.PSObject.Properties | ForEach-Object { $_.Name } | Sort-Object { $_ } -CaseSensitive)
$header = @(
    '# known-events.txt - allow-list of `event=<name>` tokens for Get-RunSummary.ps1 (unknown-event detection).',
    "# GENERATED $(Get-Date -Format 'yyyy-MM-dd HH:mm') by scripts\Update-KnownEvents.ps1 FROM references\events-schema.json (single source of truth) - do not edit by hand.",
    '# Sources of the schema: every event=<name> literal in DEMO\ngx_dlss_demo\*.cpp|*.h (TemporalDiagnostics.cpp, DemoMain.cpp, NGXWrapper.cpp, ...),',
    '#          ROOT\OptiScaler\dllmain.cpp, AddonResourceSnapshot.h, AddonSwapchainEpochs.h + names/fields observed in runs.',
    '# Update: edit the schema with Update-EventsSchema.ps1 (-FromSources / -FromRuns / -AddEvent), then run Update-KnownEvents.ps1.',
    '#         Add a name only after deciding the new event is intended; an unexpected name is what triggers NEEDS_FULL_READ.',
    '# One name per line; lines starting with # are comments.'
)
[System.IO.File]::WriteAllText($OutFile, ((@($header) + $names) -join "`r`n") + "`r`n", (New-Object System.Text.ASCIIEncoding))
Write-Output "KNOWN_EVENTS file=$OutFile total=$($names.Count) source=events-schema.json"
