<#
.SYNOPSIS
  Compact, FULL-read summary of one or more harness run folders (tool 1 of the stage-harness skill).

.DESCRIPTION
  Reads EVERY file under <run>\results\ (streamed in full, no tail/head) plus harness-stdout.log, harness-stderr.log,
  unified-console.log and results\harness-phase.log, and prints one table per run:
    per case: PASS/FAIL, ExitCode, NGX evaluation events, logger_shutdown clean (dropped=0 file_write_failed=0 truncated=0),
    trace_end present with write_failed=0, status=error count, aa_fallback count, unknown-event count,
  plus the key V3 summary lines verbatim (MV_SANITY, JITTER_DELTA, ...), harness-hang files, FILES_READ/BYTES_READ.

  Unknown-event detection: every `event=<name>` found anywhere is compared with references\known-events.txt.

  Exit code: 0 = nothing needs a human full read; 2 = at least one run prints `NEEDS_FULL_READ reason=<...>`
  (any FAIL, ExitCode != 0 or missing, unclean logger_shutdown, missing trace_end / write_failed != 0, status=error > 0,
  aa_fallback > 0, harness-hang file, unknown events > 0, missing results). Escalate to a full manual read in that case.

  Read-only: never writes inside run folders.

.PARAMETER RunDir
  One or more run folders (full path, or just the name like run-20261221-040414, resolved under -RunsRoot).
.PARAMETER Latest
  Use the newest N folders named run-* under -RunsRoot instead of -RunDir.
.PARAMETER RunsRoot
  Default: <ROOT>\harness-runs (ROOT auto-detected by walking up to unified-dx11-harness.ps1).
.PARAMETER KnownEvents
  Default: ..\references\known-events.txt
.PARAMETER Json
  Emit one JSON document (all runs) instead of text.
.PARAMETER AsObject
  Emit PSCustomObjects only (used by Invoke-StageRegression.ps1); sets the exit code like the text mode.
.PARAMETER NoKeyLines
  Omit the verbatim V3 key lines (table + verdict only).

.EXAMPLE
  powershell -NoProfile -File Get-RunSummary.ps1 -RunDir run-20261221-040414
.EXAMPLE
  powershell -NoProfile -File Get-RunSummary.ps1 -Latest 3 -NoKeyLines
#>
[CmdletBinding()]
param(
    [string[]]$RunDir = @(),
    [ValidateRange(0, 500)][int]$Latest = 0,
    [string]$RunsRoot = '',
    [string]$KnownEvents = '',
    [switch]$Json,
    [switch]$AsObject,
    [switch]$NoKeyLines
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '_RunScanner.ps1')
# powershell -File passes 'a,b' as ONE string: split it.
$RunDir = @($RunDir | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

# --- locate ROOT / defaults -------------------------------------------------------------------------------------------
if (-not $RunsRoot) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT (unified-dx11-harness.ps1) above the script; pass -RunsRoot.' }
    $RunsRoot = Join-Path $d 'harness-runs'
}
if (-not $KnownEvents) { $KnownEvents = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\known-events.txt' }
if (-not (Test-Path -LiteralPath $KnownEvents -PathType Leaf)) { throw "known-events file missing: $KnownEvents" }
$known = New-Object 'System.Collections.Generic.HashSet[string]'
foreach ($l in [System.IO.File]::ReadAllLines($KnownEvents)) {
    $t = $l.Trim()
    if ($t -and -not $t.StartsWith('#')) { [void]$known.Add($t) }
}

# --- resolve runs -----------------------------------------------------------------------------------------------------
$runs = @()
if ($Latest -gt 0) {
    $runs = @(Get-ChildItem -LiteralPath $RunsRoot -Directory -Filter 'run-*' | Sort-Object Name -Descending | Select-Object -First $Latest | Sort-Object Name | ForEach-Object { $_.FullName })
} else {
    foreach ($r in $RunDir) {
        if (Test-Path -LiteralPath $r -PathType Container) { $runs += (Resolve-Path -LiteralPath $r).Path }
        elseif (Test-Path -LiteralPath (Join-Path $RunsRoot $r) -PathType Container) { $runs += (Resolve-Path -LiteralPath (Join-Path $RunsRoot $r)).Path }
        else { throw "Run folder not found: $r" }
    }
}
if (-not $runs.Count) { throw 'Give -RunDir <run>[,<run>] or -Latest N.' }

$keyPrefix = '^(MV_SANITY|JITTER_DELTA|NGX_PARAM_READBACK|TRACE_INTEGRITY|SCENE_ALPHA_TIE_[A-Z]+|SCENE_ALPHA_LIMIT|LIMIT_VS_CHANGED|SCENE_OPAQUE_CEILING|GBUFFER_IDENTITY|IDENTITY_CROSSCHECK|IDENTITY_HASH_CONTROL|FRAME1_MV|HUD_RESOURCES|HARNESS_SUMMARY|HARNESS_FAILURE|STAGING_SIZE)\b'
$textExt = @('.log', '.txt')

function Get-ShutdownClean([string]$line) {
    return ($line -match '\bdropped=0\b') -and ($line -match '\bfile_write_failed=0\b') -and ($line -match '\btruncated=0\b')
}

$summaries = New-Object System.Collections.ArrayList
$anyNeeds = $false

foreach ($run in $runs) {
    $runName = Split-Path -Leaf $run
    $results = Join-Path $run 'results'
    $reasons = New-Object System.Collections.ArrayList
    $filesRead = 0; $bytesRead = 0L
    $unknown = @{}           # name -> @{count; file}
    $perCase = @{}           # case -> accumulators
    function Get-CaseAcc([string]$name) {
        if (-not $perCase.ContainsKey($name)) {
            $perCase[$name] = [pscustomobject]@{ Case = $name; Ngx = 0; LogFiles = 0; Shutdowns = 0; ShutdownClean = 0; TraceFiles = 0
                TraceEnds = 0; TraceEndOk = 0; StatusError = 0; AaFallback = 0; Unknown = 0; Files = 0; Bytes = 0L }
        }
        return $perCase[$name]
    }

    # 1) every file of results\ (recursive)
    $fileList = @()
    if (Test-Path -LiteralPath $results -PathType Container) {
        $fileList = @(Get-ChildItem -LiteralPath $results -Recurse -File)
    } else { [void]$reasons.Add('results_missing') }
    # 2) run-level logs
    $runLogs = @('harness-stdout.log', 'harness-stderr.log', 'unified-console.log') | ForEach-Object { Join-Path $run $_ } | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }

    $resultsFull = if (Test-Path -LiteralPath $results) { (Resolve-Path -LiteralPath $results).Path.TrimEnd('\') } else { '' }
    $all = @()
    foreach ($f in $fileList) { $all += [pscustomobject]@{ Path = $f.FullName; Level = 'case' } }
    foreach ($f in $runLogs)  { $all += [pscustomobject]@{ Path = $f; Level = 'run' } }

    foreach ($item in $all) {
        $isText = $textExt -contains ([System.IO.Path]::GetExtension($item.Path).ToLowerInvariant())
        $scan = [StageHarness.FileScan]::Scan($item.Path, $isText)
        $filesRead++; $bytesRead += $scan.Bytes
        $caseName = '(run)'
        if ($item.Level -eq 'case') {
            $rel = $item.Path.Substring($resultsFull.Length + 1)
            $caseName = if ($rel.Contains('\')) { $rel.Substring(0, $rel.IndexOf('\')) } else { '(results-root)' }
        }
        $acc = Get-CaseAcc $caseName
        $acc.Files++; $acc.Bytes += $scan.Bytes
        if (-not $isText) { continue }
        $leaf = Split-Path -Leaf $item.Path
        $acc.StatusError += $scan.StatusError
        foreach ($kv in $scan.Events.GetEnumerator()) {
            if ($kv.Key -eq 'ngx_dx11_evaluate_result') { $acc.Ngx += $kv.Value }
            if ($kv.Key -eq 'aa_fallback') { $acc.AaFallback += $kv.Value }
            if (-not $known.Contains($kv.Key)) {
                $acc.Unknown += $kv.Value
                if (-not $unknown.ContainsKey($kv.Key)) { $unknown[$kv.Key] = [pscustomobject]@{ Name = $kv.Key; Count = 0; File = $item.Path } }
                $unknown[$kv.Key].Count += $kv.Value
            }
        }
        if ($leaf -like 'OptiScaler-ReShade_*.log') {
            $acc.LogFiles++
            foreach ($s in $scan.LoggerShutdown) { $acc.Shutdowns++; if (Get-ShutdownClean $s) { $acc.ShutdownClean++ } }
        }
        if ($leaf -like 'TemporalInputs_*.log') {
            $acc.TraceFiles++
            foreach ($t in $scan.TraceEnd) { $acc.TraceEnds++; if ($t -match '\bwrite_failed=0\b') { $acc.TraceEndOk++ } }
        }
    }

    # 3) stdout/stderr parse: per-case verdicts, key lines, exit code, hangs
    $stdoutPath = Join-Path $run 'harness-stdout.log'
    $stderrPath = Join-Path $run 'harness-stderr.log'
    $stdoutLines = if (Test-Path -LiteralPath $stdoutPath) { [System.IO.File]::ReadAllLines($stdoutPath) } else { @() }
    $stderrLines = if (Test-Path -LiteralPath $stderrPath) { [System.IO.File]::ReadAllLines($stderrPath) } else { @() }
    $verdict = @{}; $summaryFailed = $null
    foreach ($l in @($stdoutLines) + @($stderrLines)) {
        if ($l -match '^PASS\s+(\S+)') { $verdict[$Matches[1]] = 'PASS' }
        elseif ($l -match '\bFAIL\s+([A-Za-z0-9_\-]+):') { $verdict[$Matches[1]] = 'FAIL' }
        if ($l -match '^HARNESS_SUMMARY\s+passed=(\d+)\s+failed=(\d+)') { $summaryFailed = [int]$Matches[2] }
    }
    $keyLines = @($stdoutLines | Where-Object { $_ -match $keyPrefix -and -not ($_ -match '^SCENE_ALPHA_TIE_CONTROL\s+\[') })
    $exitCode = $null
    $ucPath = Join-Path $run 'unified-console.log'
    if (Test-Path -LiteralPath $ucPath) {
        foreach ($l in [System.IO.File]::ReadAllLines($ucPath)) { if ($l -match '^ExitCode:\s*(-?\d+)') { $exitCode = [int]$Matches[1] } }
    }
    $hangs = @(Get-ChildItem -LiteralPath $run -Filter 'harness-hang*' -File -ErrorAction SilentlyContinue)
    if (Test-Path -LiteralPath $results) { $hangs += @(Get-ChildItem -LiteralPath $results -Recurse -Filter 'harness-hang*' -File -ErrorAction SilentlyContinue) }

    # 4) rows
    $caseNames = @($perCase.Keys | Where-Object { $_ -notin @('(run)', '(results-root)') })
    foreach ($v in $verdict.Keys) { if ($caseNames -notcontains $v) { $caseNames += $v } }
    $rows = @()
    foreach ($cn in ($caseNames | Sort-Object)) {
        $a = Get-CaseAcc $cn
        $res = if ($verdict.ContainsKey($cn)) { $verdict[$cn] } else { 'NORESULT' }
        # E1.7a: renderdoc-* cases run WITHOUT ReShade/the add-on, so no OptiScaler-ReShade_*.log may exist (their presence is the failure).
        $shutOk = if ($cn -like 'renderdoc-*') { ($a.LogFiles -eq 0 -and $a.Shutdowns -eq 0) } else { ($a.LogFiles -gt 0 -and $a.Shutdowns -ge $a.LogFiles -and $a.ShutdownClean -eq $a.Shutdowns) }
        $traceOk = ($a.TraceFiles -gt 0 -and $a.TraceEnds -ge $a.TraceFiles -and $a.TraceEndOk -eq $a.TraceEnds)
        $rows += [pscustomobject]@{
            Case = $cn; Result = $res; ExitCode = $exitCode; NgxEvals = $a.Ngx
            ShutdownClean = ('{0}/{1}' -f $a.ShutdownClean, [Math]::Max($a.LogFiles, $a.Shutdowns)); ShutdownOk = $shutOk
            TraceEnd = ('{0}/{1}' -f $a.TraceEndOk, $a.TraceFiles); TraceEndOk = $traceOk
            StatusError = $a.StatusError; AaFallback = $a.AaFallback; Unknown = $a.Unknown; Files = $a.Files; Bytes = $a.Bytes
        }
        if ($res -ne 'PASS') { [void]$reasons.Add("case_$($cn)_$($res.ToLower())") }
        if (-not $shutOk) { [void]$reasons.Add("case_$($cn)_logger_shutdown_unclean") }
        if (-not $traceOk) { [void]$reasons.Add("case_$($cn)_trace_end_missing_or_write_failed") }
        if ($a.StatusError -gt 0) { [void]$reasons.Add("case_$($cn)_status_error=$($a.StatusError)") }
        if ($a.AaFallback -gt 0) { [void]$reasons.Add("case_$($cn)_aa_fallback=$($a.AaFallback)") }
    }
    if (-not $caseNames.Count) { [void]$reasons.Add('no_cases') }
    foreach ($cn in @('(run)', '(results-root)')) {
        if ($perCase.ContainsKey($cn)) { $a = $perCase[$cn]; if ($a.StatusError -gt 0) { [void]$reasons.Add("$cn status_error=$($a.StatusError)") } }
    }
    if ($null -eq $exitCode) { [void]$reasons.Add('exitcode_missing') } elseif ($exitCode -ne 0) { [void]$reasons.Add("exitcode=$exitCode") }
    if ($null -ne $summaryFailed -and $summaryFailed -gt 0) { [void]$reasons.Add("harness_summary_failed=$summaryFailed") }
    if ($null -eq $summaryFailed) { [void]$reasons.Add('harness_summary_missing') }
    if ($hangs.Count) { [void]$reasons.Add("hang_files=$($hangs.Count)") }
    $unknownTotal = 0; foreach ($u in $unknown.Values) { $unknownTotal += $u.Count }
    if ($unknownTotal -gt 0) { [void]$reasons.Add("unknown_events=$unknownTotal") }
    $needs = ($reasons.Count -gt 0)
    if ($needs) { $anyNeeds = $true }

    [void]$summaries.Add([pscustomobject]@{
        Run = $runName; Path = $run; ExitCode = $exitCode; Cases = $rows; KeyLines = $keyLines
        HangFiles = @($hangs | ForEach-Object { $_.FullName }); StderrBytes = $(if (Test-Path -LiteralPath $stderrPath) { (Get-Item -LiteralPath $stderrPath).Length } else { 0 })
        UnknownEvents = @($unknown.Values | Sort-Object Name); UnknownTotal = $unknownTotal
        FilesRead = $filesRead; BytesRead = $bytesRead; NeedsFullRead = $needs; Reasons = @($reasons)
    })
}

if ($AsObject) { $summaries; if ($anyNeeds) { exit 2 } else { exit 0 } }
if ($Json) { $summaries | ConvertTo-Json -Depth 6; if ($anyNeeds) { exit 2 } else { exit 0 } }

foreach ($s in $summaries) {
    Write-Output ('=== {0}  ExitCode={1}  stderr_bytes={2}  hang_files={3}' -f $s.Run, $(if ($null -eq $s.ExitCode) { 'NA' } else { $s.ExitCode }), $s.StderrBytes, $s.HangFiles.Count)
    $fmt = '{0,-24} {1,-8} {2,4} {3,5} {4,9} {5,8} {6,4} {7,4} {8,4}'
    Write-Output ($fmt -f 'Case', 'Result', 'Exit', 'NGX', 'Shutdown', 'TraceEnd', 'Err', 'AaFb', 'Unk')
    foreach ($r in $s.Cases) {
        Write-Output ($fmt -f $r.Case, $r.Result, $(if ($null -eq $r.ExitCode) { 'NA' } else { $r.ExitCode }), $r.NgxEvals, $r.ShutdownClean, $r.TraceEnd, $r.StatusError, $r.AaFallback, $r.Unknown)
    }
    foreach ($u in $s.UnknownEvents) { Write-Output ("UNKNOWN_EVENT name={0} count={1} first_file={2}" -f $u.Name, $u.Count, $u.File) }
    foreach ($h in $s.HangFiles) { Write-Output "HANG_FILE $h" }
    if (-not $NoKeyLines -and $s.KeyLines.Count) { Write-Output '--- key lines (verbatim, harness-stdout.log) ---'; $s.KeyLines | ForEach-Object { Write-Output $_ } }
    Write-Output ("FILES_READ={0} BYTES_READ={1}" -f $s.FilesRead, $s.BytesRead)
    if ($s.NeedsFullRead) { Write-Output ("NEEDS_FULL_READ run={0} reason={1}" -f $s.Run, ($s.Reasons -join ';')) }
    else { Write-Output ("RUN_OK run={0} (no escalation needed)" -f $s.Run) }
}
if ($anyNeeds) { exit 2 } else { exit 0 }
