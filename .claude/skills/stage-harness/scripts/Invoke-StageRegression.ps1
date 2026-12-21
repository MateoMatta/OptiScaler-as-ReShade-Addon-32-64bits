<#
.SYNOPSIS
  Runs the stage regression ladder through unified-dx11-harness.ps1 and prints/writes one summary table (tool 2).

.DESCRIPTION
  Sequential (one harness at a time: 16 GB RAM), each run through U = ROOT\unified-dx11-harness.ps1 with -ContinueOnError -FastExit:
    01 mandatory cycle   -SceneJitterOnly -SceneCoverageCapture   (builds on the first run unless -SkipBuild)
    02..08 selectors     -SceneSamplingOnly -CombinedOnly -ResizeDlssOnly -MultiSwapOnly -GpuPipelineOnly -HudOnly -Frame1MvOnly
    09 (only with -ReverseView)  -SceneJitterOnly -SceneCoverageCapture -SceneReverseView
    10 full suite        (no selector)
  Runs after the first (and every run with -SkipBuild) get -SkipOptiBuild -SkipDemoBuild.
  The run folder of each launch is the newest harness-runs\run-* that did not exist before the launch.
  Console output of each launch goes to <WorkDir>\regression-<stamp>\NN-<name>.txt (scratch, not in the run folders).
  At the end Get-RunSummary.ps1 (full read) is called on all new runs; the table is printed and written to
  <ROOT>\harness-runs\regression-<stamp>.md (a new file next to, not inside, the run folders).
  -DryRun (alias -WhatIf) prints the planned commands and does nothing else.
  Exit code: 0 all runs clean, 2 at least one run needs a full read / failed, 3 a launch produced no run folder.

.PARAMETER SkipBuild       Never build (adds -SkipOptiBuild -SkipDemoBuild to every run, including the first).
.PARAMETER ReverseView     Add run 09 (-SceneReverseView control).
.PARAMETER StopOnFailure   Stop after the first launch whose launch exit code is not 0 (summary of what ran so far is still produced).
.PARAMETER FailFast        Stop after the first step whose run needs a full read per Get-RunSummary.ps1 (FAIL, exit != 0, unclean shutdown...).
                           The final table covers the steps that ran. Default off: all steps run as before.
.PARAMETER AutoSkipBuild   Pass -AutoSkipBuild to U on the first launch (ignored with -SkipBuild).
.PARAMETER DryRun          Print the planned commands only.
.PARAMETER SecondsPerCase  Forwarded to U (8..120, default: U's own default).
.PARAMETER WorkDir         Scratch root for the console captures.

.EXAMPLE
  powershell -NoProfile -File Invoke-StageRegression.ps1 -ReverseView -DryRun
.EXAMPLE
  powershell -NoProfile -File Invoke-StageRegression.ps1 -SkipBuild -ReverseView -StopOnFailure
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [switch]$ReverseView,
    [switch]$StopOnFailure,
    [switch]$FailFast,        # stop at the first step whose run is not OK per Get-RunSummary (default: unchanged, every step runs)
    [switch]$AutoSkipBuild,   # forward U's opt-in hash cache to the first launch (build only if sources changed)
    [Alias('WhatIf')][switch]$DryRun,
    [ValidateRange(0, 120)][int]$SecondsPerCase = 0,
    [string]$WorkDir = (Join-Path $env:TEMP 'stage-harness')
)
$ErrorActionPreference = 'Stop'
$d = $PSScriptRoot
while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
if (-not $d) { throw 'Cannot locate ROOT (unified-dx11-harness.ps1).' }
$root = $d
$U = Join-Path $root 'unified-dx11-harness.ps1'
$runsRoot = Join-Path $root 'harness-runs'
$summaryScript = Join-Path $PSScriptRoot 'Get-RunSummary.ps1'

$plan = New-Object System.Collections.ArrayList
[void]$plan.Add([pscustomobject]@{ Name = 'cycle'; Args = '-SceneJitterOnly -SceneCoverageCapture' })
foreach ($s in 'SceneSamplingOnly', 'CombinedOnly', 'ResizeDlssOnly', 'MultiSwapOnly', 'GpuPipelineOnly', 'HudOnly', 'Frame1MvOnly') {
    [void]$plan.Add([pscustomobject]@{ Name = $s; Args = "-$s" })
}
if ($ReverseView) { [void]$plan.Add([pscustomobject]@{ Name = 'reverse-view'; Args = '-SceneJitterOnly -SceneCoverageCapture -SceneReverseView' }) }
[void]$plan.Add([pscustomobject]@{ Name = 'full-suite'; Args = ' ' })   # ' ' = no selector: V3 runs every case

function Get-LaunchParams($index, $step) {
    $p = [ordered]@{ HarnessArgs = $step.Args; ContinueOnError = $true; FastExit = $true }
    if ($SkipBuild -or $index -gt 0) { $p['SkipOptiBuild'] = $true; $p['SkipDemoBuild'] = $true }
    elseif ($AutoSkipBuild) { $p['AutoSkipBuild'] = $true }
    if ($SecondsPerCase -gt 0) { $p['SecondsPerCase'] = $SecondsPerCase }
    return $p
}
function Format-Command($p) {
    $t = "& `"$U`""
    foreach ($k in $p.Keys) { if ($p[$k] -is [bool]) { $t += " -$k" } else { $t += " -$k '$($p[$k])'" } }
    return $t
}

if ($DryRun) {
    $i = 0
    foreach ($step in $plan) { $i++; Write-Output ("PLAN {0:00} {1,-14} {2}" -f $i, $step.Name, (Format-Command (Get-LaunchParams ($i - 1) $step))) }
    Write-Output ("PLAN_TOTAL commands={0} (DryRun: nothing was run)" -f $plan.Count)
    exit 0
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$capDir = Join-Path $WorkDir "regression-$stamp"
New-Item -ItemType Directory -Path $capDir -Force | Out-Null
$launched = New-Object System.Collections.ArrayList
$stop = $false
$noFolder = $false
$i = 0
foreach ($step in $plan) {
    $i++
    if ($stop) { break }
    $before = @(Get-ChildItem -LiteralPath $runsRoot -Directory -Filter 'run-*' | ForEach-Object { $_.Name })
    $launchTime = Get-Date
    $p = Get-LaunchParams ($i - 1) $step
    $cap = Join-Path $capDir ("{0:00}-{1}.txt" -f $i, $step.Name)
    Write-Output ("LAUNCH {0:00}/{1} {2} {3}" -f $i, $plan.Count, $step.Name, (Format-Command $p))
    $exit = $null
    try {
        & $U @p *>&1 | Out-File -FilePath $cap -Encoding ascii
        $exit = $LASTEXITCODE
    } catch {
        $exit = 99
        "LAUNCH_EXCEPTION $_" | Out-File -FilePath $cap -Encoding ascii -Append
    }
    $after = @(Get-ChildItem -LiteralPath $runsRoot -Directory -Filter 'run-*' | Where-Object { $before -notcontains $_.Name -and $_.CreationTime -ge $launchTime.AddSeconds(-2) } | Sort-Object Name)
    $run = if ($after.Count) { $after[$after.Count - 1].Name } else { $null }
    if (-not $run) { $noFolder = $true; Write-Output ("RUN_FOLDER_NOT_FOUND step={0} launch_exit={1} capture={2}" -f $step.Name, $exit, $cap); [void]$launched.Add([pscustomobject]@{ Step = $step.Name; Run = $null; LaunchExit = $exit }); break }
    Write-Output ("DONE {0:00} {1} run={2} launch_exit={3}" -f $i, $step.Name, $run, $exit)
    [void]$launched.Add([pscustomobject]@{ Step = $step.Name; Run = $run; LaunchExit = $exit })
    if ($StopOnFailure -and $exit -ne 0) { $stop = $true; Write-Output "STOP_ON_FAILURE after $($step.Name)" }
    if ($FailFast -and -not $stop) {
        $null = & $summaryScript -RunDir $run -RunsRoot $runsRoot -AsObject
        if ($LASTEXITCODE -ne 0 -or $exit -ne 0) { $stop = $true; Write-Output "FAIL_FAST step=$($step.Name) run=$run (not OK) - remaining steps skipped" }
    }
}

# ---- final summary (full read of every new run) ------------------------------------------------------------------------
$withRun = @($launched | Where-Object { $_.Run })
$summaries = @()
if ($withRun.Count) {
    $summaries = @(& $summaryScript -RunDir @($withRun | ForEach-Object { $_.Run }) -RunsRoot $runsRoot -AsObject)
    $anyNeeds = ($LASTEXITCODE -eq 2)
}
else { $anyNeeds = $false }
$fmt = '| {0,-2} | {1,-14} | {2,-20} | {3,4} | {4,5} | {5,4} | {6,4} | {7,8} | {8} |'
$lines = New-Object System.Collections.ArrayList
[void]$lines.Add("# Stage regression $stamp")
[void]$lines.Add('')
[void]$lines.Add('| #  | Step           | Run                  | Exit | Cases | Pass | Fail | NGXevals | Verdict |')
[void]$lines.Add('|----|----------------|----------------------|------|-------|------|------|----------|---------|')
$n = 0
foreach ($l in $launched) {
    $n++
    $s = $summaries | Where-Object { $_.Run -eq $l.Run } | Select-Object -First 1
    if ($s) {
        $pass = @($s.Cases | Where-Object { $_.Result -eq 'PASS' }).Count
        $ngx = ($s.Cases | Measure-Object NgxEvals -Sum).Sum
        $verdict = if ($s.NeedsFullRead) { 'NEEDS_FULL_READ ' + ($s.Reasons -join ';') } else { 'OK' }
        [void]$lines.Add(($fmt -f $n, $l.Step, $l.Run, $s.ExitCode, $s.Cases.Count, $pass, ($s.Cases.Count - $pass), $ngx, $verdict))
    } else { [void]$lines.Add(($fmt -f $n, $l.Step, '(no run folder)', $l.LaunchExit, 0, 0, 0, 0, 'NO_RUN_FOLDER')) }
}
foreach ($s in $summaries) {
    [void]$lines.Add(''); [void]$lines.Add("## $($s.Run)  (files_read=$($s.FilesRead) bytes_read=$($s.BytesRead))"); [void]$lines.Add('')
    [void]$lines.Add('| Case | Result | NGX | Shutdown | TraceEnd | Err | AaFb | Unk |'); [void]$lines.Add('|---|---|---|---|---|---|---|---|')
    foreach ($c in $s.Cases) { [void]$lines.Add("| $($c.Case) | $($c.Result) | $($c.NgxEvals) | $($c.ShutdownClean) | $($c.TraceEnd) | $($c.StatusError) | $($c.AaFallback) | $($c.Unknown) |") }
}
$mdPath = Join-Path $runsRoot "regression-$stamp.md"
[System.IO.File]::WriteAllText($mdPath, (($lines -join "`r`n") + "`r`n"), (New-Object System.Text.ASCIIEncoding))
$lines | ForEach-Object { Write-Output $_ }
Write-Output "REGRESSION_TABLE file=$mdPath"
if ($noFolder) { exit 3 }
if ($anyNeeds -or @($launched | Where-Object { $_.LaunchExit -ne 0 }).Count) { exit 2 }
exit 0
