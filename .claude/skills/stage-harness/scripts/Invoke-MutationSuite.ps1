<#
.SYNOPSIS
  Automated mutation suite: runs the fixed library references\mutations.json (replay mutations) and requires that EVERY mutation
  FAILS the V3 replay while the unmutated control of each baseline PASSES.

.DESCRIPTION
  Replay mode only (V3 -ReplayDir): CPU/disk work, the demo and the GPU are never launched. Each mutation works on its own scratch
  copy of the baseline run's results\ (created by Invoke-ReplayMutation.ps1 under <WorkDir>\mutsuite-<stamp>\...); the run folders are
  never touched. Mutations run in parallel as separate powershell.exe jobs (-Throttle, default 4; 16 GB RAM). The suite deletes only
  its own scratch folder <WorkDir>\mutsuite-<stamp> at the end (use -KeepScratch to keep it).
  Output: one line per entry (CONTROL/MUTATION id verdict first_failure), then
     MUTATION_SUITE killed=<N>/<M> controls_pass=<ok>/<n> elapsed_s=<s> throttle=<t>
  Exit 0 only when killed == M and every control passed; 1 otherwise.

.PARAMETER Only   Run only these mutation ids (comma separated).
.PARAMETER Serial Throttle 1 (for timing comparisons).
.PARAMETER ReplayTimeoutSec Wall-clock limit per replay (default 300 s; passed to Invoke-ReplayMutation -TimeoutSec). A replay that exceeds it
                  is killed (its own process tree only) and counted HUNG: the suite FAILS (a hang is never "killed"). Summary prints hung=<n>.
.PARAMETER HarnessScript Test hook (proves the timeout): run this script instead of V3.

.EXAMPLE
  powershell -NoProfile -File Invoke-MutationSuite.ps1
#>
[CmdletBinding()]
param(
    [string]$Library = '',
    [ValidateRange(1, 8)][int]$Throttle = 4,
    [string[]]$Only = @(),
    [switch]$Serial,
    [switch]$KeepScratch,
    [ValidateRange(5, 36000)][int]$ReplayTimeoutSec = 300,
    [string]$HarnessScript = '',
    [string]$WorkDir = (Join-Path $env:TEMP 'stage-harness')
)
$ErrorActionPreference = 'Stop'
$Only = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if ($Serial) { $Throttle = 1 }
if (-not $Library) { $Library = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\mutations.json' }
$lib = [System.IO.File]::ReadAllText($Library) | ConvertFrom-Json
$replayScript = Join-Path $PSScriptRoot 'Invoke-ReplayMutation.ps1'
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$scratch = Join-Path $WorkDir ('mutsuite-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + $PID)
New-Item -ItemType Directory -Path $scratch -Force | Out-Null

$muts = @($lib.mutations | Where-Object { -not $Only.Count -or $Only -contains $_.id })
$allIds = @($lib.mutations | ForEach-Object { $_.id })
$unknownIds = @($Only | Where-Object { $allIds -notcontains $_ })
if ($unknownIds.Count) { Write-Output "MUTATION_SUITE ERROR unknown -Only id(s): $($unknownIds -join ',')"; exit 1 }
$baselines = @($muts | ForEach-Object { $_.baseline } | Sort-Object -Unique)
$work = New-Object System.Collections.ArrayList
# A baseline whose run must FAIL (a refused backend) says so: "controlExpect": "FAIL" + "controlReason" (regex on first_failure).
foreach ($b in $baselines) { $bx = $lib.baselines.$b; [void]$work.Add([pscustomobject]@{ Id = "control-$b"; Kind = 'CONTROL'; Baseline = $b; Mutation = 'None'; Expect = $(if ($bx.controlExpect) { $bx.controlExpect } else { 'PASS' }); Reason = $bx.controlReason; Spec = $null }) }
# An entry with "expect": "PASS" is a control mutation (a change the assertions must accept); it counts with the controls.
foreach ($m in $muts) { $pass = $m.expect -eq 'PASS'; [void]$work.Add([pscustomobject]@{ Id = $m.id; Kind = $(if ($pass) { 'CONTROL' } else { 'MUTATION' }); Baseline = $m.baseline; Mutation = $m.mutation; Expect = $(if ($pass) { 'PASS' } else { 'FAIL' }); Reason = $m.reason; Spec = $m }) }

$jobBlock = {
    param($script, $argList)
    $out = & powershell.exe -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass -File $script @argList 2>&1 | ForEach-Object { "$_" }
    $v = @($out | Where-Object { $_ -match '^VERDICT=' } | Select-Object -Last 1)
    [pscustomobject]@{ Line = $(if ($v.Count) { $v[0] } else { 'VERDICT=ERROR first_failure=no_verdict_line: ' + (($out | Select-Object -Last 3) -join ' | ') }); Exit = $LASTEXITCODE }
}
$running = @{}
$results = @{}
$queue = New-Object System.Collections.Queue
foreach ($w in $work) { $queue.Enqueue($w) }
# controls first (they are at the head of the queue); mutations of a baseline wait until nothing else is needed: they are independent, so no ordering needed.
while ($queue.Count -gt 0 -or $running.Count -gt 0) {
    while ($queue.Count -gt 0 -and $running.Count -lt $Throttle) {
        $w = $queue.Dequeue()
        $bl = $lib.baselines.($w.Baseline)
        $a = @('-RunDir', $bl.run, '-Selector', $bl.selector, '-Mutation', $w.Mutation, '-WorkDir', (Join-Path $scratch $w.Id), '-Case', $bl.case, '-TimeoutSec', [string]$ReplayTimeoutSec)
        if ($HarnessScript) { $a += @('-HarnessScript', $HarnessScript) }
        if ($w.Spec) {
            if ($w.Spec.pattern) { $a += @('-Pattern', [string]$w.Spec.pattern) }
            if ($w.Spec.text) { $a += @('-Text', [string]$w.Spec.text) }
            if ($null -ne $w.Spec.replacement -and $w.Mutation -eq 'ReplaceText') { $a += @('-Replacement', [string]$w.Spec.replacement) }
            if ($w.Spec.noTraceEndFix) { $a += '-NoTraceEndFix' }
            if ($w.Spec.firstOnly) { $a += '-FirstOnly' }
            if ($w.Spec.traceGlob) { $a += @('-TraceGlob', [string]$w.Spec.traceGlob) }   # E1.8a: mutate the add-on log instead of the demo trace
        }
        New-Item -ItemType Directory -Path (Join-Path $scratch $w.Id) -Force | Out-Null
        $job = Start-Job -ScriptBlock $jobBlock -ArgumentList $replayScript, (, $a)
        $running[$job.Id] = @{ Job = $job; Item = $w; Started = [DateTime]::UtcNow }
    }
    Start-Sleep -Milliseconds 500
    foreach ($id in @($running.Keys)) {
        $r = $running[$id]
        if ($r.Job.State -eq 'Running' -and ([DateTime]::UtcNow - $r.Started).TotalSeconds -gt ($ReplayTimeoutSec + 120)) {
            # backstop: the replay script itself failed to enforce its timeout; stop the job (replay's own tree is killed by its timeout path)
            Stop-Job -Job $r.Job
            $results[$r.Item.Id] = 'VERDICT=HUNG first_failure=suite_backstop_timeout_job_stopped'
            Remove-Job -Job $r.Job -Force; $running.Remove($id); continue
        }
        if ($r.Job.State -in 'Completed', 'Failed', 'Stopped') {
            $o = @(Receive-Job -Job $r.Job -ErrorAction SilentlyContinue)
            $res = if ($o.Count) { $o[$o.Count - 1] } else { [pscustomobject]@{ Line = 'VERDICT=ERROR first_failure=job_returned_nothing'; Exit = -1 } }
            $results[$r.Item.Id] = $res.Line
            Remove-Job -Job $r.Job -Force
            $running.Remove($id)
        }
    }
}
$killed = 0; $ctrlOk = 0; $ctrlN = 0; $errors = 0; $hungN = 0
$fullLines = New-Object System.Collections.ArrayList   # untruncated first_failure of every entry, written outside the deleted scratch
foreach ($w in $work) {
    $line = $results[$w.Id]
    $verdict = if ($line -match '^VERDICT=(PASS|FAIL|HUNG)') { $Matches[1] } else { 'ERROR' }
    $ff = if ($line -match 'first_failure=(.*?)\s+REPLAY_DIR=') { $Matches[1] } elseif ($line -match 'first_failure=(.*)$') { $Matches[1] } else { '' }
    [void]$fullLines.Add("$($w.Id) verdict=$verdict first_failure=$ff")
    if ($ff.Length -gt 220) { $ff = $ff.Substring(0, 220) + '...[truncated; full text in first_failures_file]' }
    $ok = ($verdict -eq $w.Expect) -and (-not $w.Reason -or ([string]$fullLines[$fullLines.Count - 1]) -match $w.Reason)
    if ($w.Kind -eq 'CONTROL') { $ctrlN++; if ($ok) { $ctrlOk++ } } elseif ($ok) { $killed++ }
    if ($verdict -eq 'ERROR') { $errors++ }
    if ($verdict -eq 'HUNG') { $hungN++ }
    Write-Output ("{0,-8} {1,-36} verdict={2} expected={3} {4} first_failure={5}" -f $w.Kind, $w.Id, $verdict, $w.Expect, $(if ($ok) { 'OK' } else { 'UNEXPECTED' }), $ff)
}
if (-not $KeepScratch) { if ($scratch.StartsWith($WorkDir) -and (Split-Path -Leaf $scratch) -like 'mutsuite-*') { Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue } }
$fullPath = "$scratch-first_failures.txt"
[System.IO.File]::WriteAllText($fullPath, (($fullLines -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
Write-Output "MUTATION_SUITE first_failures_file=$fullPath"
$sw.Stop()
$total = @($muts | Where-Object { $_.expect -ne 'PASS' }).Count
Write-Output ("MUTATION_SUITE killed={0}/{1} controls_pass={2}/{3} hung={6} elapsed_s={4} throttle={5}" -f $killed, $total, $ctrlOk, $ctrlN, [math]::Round($sw.Elapsed.TotalSeconds, 1), $Throttle, $hungN)
if ($killed -eq $total -and $ctrlOk -eq $ctrlN -and $hungN -eq 0) { exit 0 } else { exit 1 }
