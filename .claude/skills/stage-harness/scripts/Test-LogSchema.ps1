<#
.SYNOPSIS
  Validates every `event=` line of one or more run folders against references\events-schema.json. Read-only.

.DESCRIPTION
  Reads (in full, streamed) every *.log / *.txt under <run>\results plus harness-stdout/stderr/unified-console logs and checks each
  event line: unknown event name, missing REQUIRED field, field value of an unexpected type (int / float / hex / word, see
  Update-EventsSchema.ps1). Extra (undeclared) fields are not an issue. Events whose schema entry has no fields yet (observed=false)
  are only checked by name.
  Output per run:  SCHEMA_OK run=<run> lines=<N>   or   SCHEMA_ISSUES run=<run> lines=<N> issues=<M>  + one line per distinct issue
  (kind, event, key, count, first example file:line). Exit 0 = all clean, 2 = at least one run has issues.

.EXAMPLE
  powershell -NoProfile -File Test-LogSchema.ps1 -RunDir run-20261221-081933,run-20261221-082126
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string[]]$RunDir,
    [string]$RunsRoot = '',
    [string]$SchemaFile = '',
    [int]$MaxIssueLines = 40
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '_SchemaScanner.ps1')
$RunDir = @($RunDir | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $RunsRoot) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -RunsRoot.' }
    $RunsRoot = Join-Path $d 'harness-runs'
}
if (-not $SchemaFile) { $SchemaFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\events-schema.json' }
$j = [System.IO.File]::ReadAllText($SchemaFile) | ConvertFrom-Json
$schema = New-Object 'System.Collections.Generic.Dictionary[string,StageHarness.SchemaEvent]'
foreach ($p in $j.events.PSObject.Properties) {
    $se = New-Object StageHarness.SchemaEvent
    $se.Observed = [bool]$p.Value.observed
    foreach ($grp in @(@('required', $true), @('optional', $false))) {
        $o = $p.Value.($grp[0])
        if ($o) { foreach ($f in $o.PSObject.Properties) { $sf = New-Object StageHarness.SchemaField; $sf.Required = $grp[1]; $sf.Type = [string]$f.Value; $se.Fields[$f.Name] = $sf } }
    }
    $schema[$p.Name] = $se
}
$any = $false
foreach ($r in $RunDir) {
    $run = if (Test-Path -LiteralPath $r -PathType Container) { (Resolve-Path -LiteralPath $r).Path } else { Join-Path $RunsRoot $r }
    if (-not (Test-Path -LiteralPath $run -PathType Container)) { throw "Run folder not found: $r" }
    $files = @()
    if (Test-Path -LiteralPath (Join-Path $run 'results')) { $files += @(Get-ChildItem -LiteralPath (Join-Path $run 'results') -Recurse -File | Where-Object { $_.Extension -in '.log', '.txt' }) }
    $files += @('harness-stdout.log', 'harness-stderr.log', 'unified-console.log' | ForEach-Object { Join-Path $run $_ } | Where-Object { Test-Path -LiteralPath $_ } | ForEach-Object { Get-Item -LiteralPath $_ })
    $issues = New-Object 'System.Collections.Generic.Dictionary[string,StageHarness.Issue]'
    $total = 0L
    foreach ($f in $files) {
        $tl = 0L
        $total += [StageHarness.SchemaScan]::Validate($f.FullName, ($f.FullName.Substring($run.Length + 1)), $schema, $issues, [ref]$tl)
    }
    $name = Split-Path -Leaf $run
    if ($issues.Count -eq 0) { Write-Output "SCHEMA_OK run=$name lines=$total" }
    else {
        $any = $true
        Write-Output "SCHEMA_ISSUES run=$name lines=$total issues=$($issues.Count)"
        $n = 0
        foreach ($it in ($issues.Values | Sort-Object Kind, Event, Key)) {
            $n++; if ($n -gt $MaxIssueLines) { Write-Output "  ... $($issues.Count - $MaxIssueLines) more"; break }
            Write-Output ("  {0} event={1} key={2} count={3} first={4}" -f $it.Kind, $it.Event, $it.Key, $it.Count, $it.Example)
        }
    }
}
if ($any) { exit 2 } else { exit 0 }
