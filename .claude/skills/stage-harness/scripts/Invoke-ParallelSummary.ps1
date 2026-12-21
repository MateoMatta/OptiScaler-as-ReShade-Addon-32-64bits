<#
.SYNOPSIS
  Runs Get-RunSummary.ps1 over many runs in parallel (PowerShell runspaces, CPU/disk only, throttle default 4). Read-only.

.DESCRIPTION
  Same full-read analysis as Get-RunSummary.ps1 (one summary object per run), but N runs at a time. The demo/GPU is never launched.
  Output: one line per run  `RUN <run> OK|NEEDS_FULL_READ files=<n> bytes=<n> [reason=...]`  and a final line
  `PARALLEL_SUMMARY runs=<N> needs_full_read=<M> elapsed_s=<s> throttle=<t>`. Exit 0 = none needs a full read, 2 = at least one does.
  Use -Detail to also print the normal per-case tables (via Get-RunSummary.ps1 text mode, one run after the other, after the parallel pass).

.PARAMETER RunDir  Runs (names under harness-runs or paths), comma separated allowed.
.PARAMETER Latest  The newest N run-* folders instead of -RunDir.
.PARAMETER Throttle Parallel runspaces (1..8, default 4; 16 GB RAM). -Serial = 1.

.EXAMPLE
  powershell -NoProfile -File Invoke-ParallelSummary.ps1 -Latest 10
#>
[CmdletBinding()]
param(
    [string[]]$RunDir = @(),
    [ValidateRange(0, 500)][int]$Latest = 0,
    [ValidateRange(1, 8)][int]$Throttle = 4,
    [switch]$Serial,
    [switch]$Detail,
    [string]$RunsRoot = ''
)
$ErrorActionPreference = 'Stop'
$RunDir = @($RunDir | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if ($Serial) { $Throttle = 1 }
if (-not $RunsRoot) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -RunsRoot.' }
    $RunsRoot = Join-Path $d 'harness-runs'
}
if ($Latest -gt 0) { $RunDir = @(Get-ChildItem -LiteralPath $RunsRoot -Directory -Filter 'run-*' | Sort-Object Name -Descending | Select-Object -First $Latest | Sort-Object Name | ForEach-Object { $_.Name }) }
if (-not $RunDir.Count) { throw 'Give -RunDir <run>[,<run>] or -Latest N.' }
# compile the shared C# scanner once, here, so the runspaces never race on Add-Type
. (Join-Path $PSScriptRoot '_RunScanner.ps1')
$summaryScript = Join-Path $PSScriptRoot 'Get-RunSummary.ps1'

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$pool = [System.Management.Automation.Runspaces.RunspaceFactory]::CreateRunspacePool(1, $Throttle)
$pool.Open()
$jobs = @()
foreach ($r in $RunDir) {
    $ps = [System.Management.Automation.PowerShell]::Create()
    $ps.RunspacePool = $pool
    [void]$ps.AddScript({ param($script, $run, $root) $ErrorActionPreference = 'Stop'; & $script -RunDir $run -RunsRoot $root -AsObject }).AddArgument($summaryScript).AddArgument($r).AddArgument($RunsRoot)
    $jobs += [pscustomobject]@{ Run = $r; PS = $ps; Handle = $ps.BeginInvoke() }
}
$needs = 0
foreach ($j in $jobs) {
    $obj = $null; $err = $null
    try { $obj = @($j.PS.EndInvoke($j.Handle)) | Select-Object -First 1 } catch { $err = $_.Exception.Message }
    if ($j.PS.Streams.Error.Count) { $err = ($j.PS.Streams.Error | ForEach-Object { "$_" }) -join ' | ' }
    if ($obj -and -not $err) {
        if ($obj.NeedsFullRead) { $needs++; Write-Output ("RUN {0} NEEDS_FULL_READ files={1} bytes={2} reason={3}" -f $obj.Run, $obj.FilesRead, $obj.BytesRead, ($obj.Reasons -join ';')) }
        else { Write-Output ("RUN {0} OK files={1} bytes={2}" -f $obj.Run, $obj.FilesRead, $obj.BytesRead) }
    } else { $needs++; Write-Output ("RUN {0} ERROR {1}" -f $j.Run, $err) }
    $j.PS.Dispose()
}
$pool.Close(); $pool.Dispose()
$sw.Stop()
Write-Output ("PARALLEL_SUMMARY runs={0} needs_full_read={1} elapsed_s={2} throttle={3}" -f $RunDir.Count, $needs, [math]::Round($sw.Elapsed.TotalSeconds, 1), $Throttle)
if ($Detail) { & $summaryScript -RunDir $RunDir -RunsRoot $RunsRoot -NoKeyLines | Out-Host }
if ($needs) { exit 2 } else { exit 0 }
