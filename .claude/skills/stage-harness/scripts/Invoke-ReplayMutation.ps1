<#
.SYNOPSIS
  Mutation test for the V3 post-run assertions: copy a run's results\ to a scratch folder, mutate the trace, replay V3 on it.

.DESCRIPTION
  1. Copies <RunDir>\results\ (or only the -Case folders) to <WorkDir>\replay-<stamp>\ (the run folder is never touched).
  2. Applies the mutation to every file matching -TraceGlob (default TemporalInputs_*.log) in the copy:
       None                 no change (control: must PASS if the run passed)
       DeleteLines          delete lines matching regex -Pattern
       InsertBeforeTraceEnd insert the literal line -Text just before event=trace_end
       ReplaceText          regex replace -Pattern with -Replacement on every line
  3. Fixes ONLY the `event=trace_end lines=N` count to the new number of lines before it (skip with -NoTraceEndFix).
  4. Runs DEMO\dx11-diagnostic-harness-V3.ps1 -ReplayDir <copy> <selector args> in a child powershell.exe (never a bash pipe),
     writes nothing into the replay copy beyond the mutation, and prints:
       VERDICT=PASS|FAIL V2_EXIT=<n> first_failure=<first HARNESS_FAILURE / FAIL / exception line or ->  REPLAY_DIR=<path>
  Script exit code: V3's exit code; with -Expect PASS|FAIL: 0 when the verdict matches the expectation, else 1.

.PARAMETER RunDir      Run folder (path or name under ROOT\harness-runs).
.PARAMETER Selector    The harness selector args used by the original run, e.g. '-SceneJitterOnly -SceneCoverageCapture'.
.PARAMETER Mutation    None | DeleteLines | InsertBeforeTraceEnd | ReplaceText
.PARAMETER Pattern     Regex for DeleteLines / ReplaceText.
.PARAMETER Text        Line to insert for InsertBeforeTraceEnd.
.PARAMETER Replacement Replacement for ReplaceText.
.PARAMETER Case        Optional case folder name(s) to copy (default: all). Use to keep scratch copies small.
.PARAMETER WorkDir     Scratch root (default: the session scratchpad folder).
.PARAMETER FirstOnly  DeleteLines only: delete just the first matching line of each file (default: every match).
.PARAMETER TimeoutSec  Wall-clock limit of the V3 replay child (default 300 s). On expiry the child's own process tree is killed
                       (taskkill /T /F on that PID only) and the verdict is HUNG (never PASS, never "killed"); exit code 124.
.PARAMETER HarnessScript Test hook: run this script instead of V3 (used to prove the timeout with a sleeper).
.PARAMETER Keep        Do not mention cleanup (the copy is never deleted by this script; delete it yourself when done).

.EXAMPLE
  powershell -NoProfile -File Invoke-ReplayMutation.ps1 -RunDir run-20261221-040211 -Selector '-SceneJitterOnly -SceneCoverageCapture' -Mutation DeleteLines -Pattern 'event=scene_alpha_limit_pixel' -Expect FAIL
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$RunDir,
    [Parameter(Mandatory)][string]$Selector,
    [ValidateSet('None', 'DeleteLines', 'InsertBeforeTraceEnd', 'ReplaceText')][string]$Mutation = 'None',
    [string]$Pattern = '',
    [string]$Text = '',
    [string]$Replacement = '',
    [string]$TraceGlob = 'TemporalInputs_*.log',
    [string[]]$Case = @(),
    [string]$WorkDir = (Join-Path $env:TEMP 'stage-harness'),
    [switch]$NoTraceEndFix,
    [switch]$FirstOnly,
    [ValidateRange(5, 36000)][int]$TimeoutSec = 300,
    [string]$HarnessScript = '',
    [ValidateSet('', 'PASS', 'FAIL')][string]$Expect = ''
)
$ErrorActionPreference = 'Stop'
$Case = @($Case | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

$d = $PSScriptRoot
while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
if (-not $d) { throw 'Cannot locate ROOT (unified-dx11-harness.ps1).' }
$root = $d
$V3 = if ($HarnessScript) { $HarnessScript } else { Join-Path $root 'external\Probe-Diagnostics-ngx_dlss_demo\dx11-diagnostic-harness-V3.ps1' }
if (-not (Test-Path -LiteralPath $V3)) { throw "V3 not found: $V3" }
$run = if (Test-Path -LiteralPath $RunDir -PathType Container) { (Resolve-Path -LiteralPath $RunDir).Path } else { Join-Path (Join-Path $root 'harness-runs') $RunDir }
$src = Join-Path $run 'results'
if (-not (Test-Path -LiteralPath $src -PathType Container)) { throw "results\ not found: $src" }
if (($Mutation -in 'DeleteLines', 'ReplaceText') -and -not $Pattern) { throw "-Pattern is required for $Mutation" }
if ($Mutation -eq 'InsertBeforeTraceEnd' -and -not $Text) { throw '-Text is required for InsertBeforeTraceEnd' }

$stamp = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + $PID   # PID suffix: parallel mutation runs never collide
$replay = Join-Path $WorkDir "replay-$stamp"
if (Test-Path -LiteralPath $replay) { throw "Replay folder exists: $replay" }
New-Item -ItemType Directory -Path $replay | Out-Null
if ($Case.Count) { foreach ($c in $Case) { Copy-Item -LiteralPath (Join-Path $src $c) -Destination (Join-Path $replay $c) -Recurse } }
else { Get-ChildItem -LiteralPath $src | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $replay -Recurse } }

$changed = 0
if ($Mutation -ne 'None') {
    foreach ($f in (Get-ChildItem -LiteralPath $replay -Recurse -File -Filter $TraceGlob)) {
        $raw = [System.IO.File]::ReadAllText($f.FullName, [System.Text.Encoding]::GetEncoding(28591))
        $eol = if ($raw.Contains("`r`n")) { "`r`n" } else { "`n" }
        $lines = New-Object 'System.Collections.Generic.List[string]'
        foreach ($l in [System.IO.File]::ReadAllLines($f.FullName, [System.Text.Encoding]::GetEncoding(28591))) { $lines.Add($l) }
        $before = $lines.Count
        switch ($Mutation) {
            'DeleteLines' {
                if ($FirstOnly) {
                    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $Pattern) { $lines.RemoveAt($i); break } }
                } else { [void]$lines.RemoveAll([Predicate[string]]{ param($l) $l -match $Pattern }) }
            }
            'InsertBeforeTraceEnd' {
                $idx = -1
                for ($i = $lines.Count - 1; $i -ge 0; $i--) { if ($lines[$i] -match '\bevent=trace_end\b') { $idx = $i; break } }
                if ($idx -lt 0) { $lines.Add($Text) } else { $lines.Insert($idx, $Text) }
            }
            'ReplaceText' { for ($i = 0; $i -lt $lines.Count; $i++) { $lines[$i] = [regex]::Replace($lines[$i], $Pattern, $Replacement) } }
        }
        if (-not $NoTraceEndFix) {
            for ($i = $lines.Count - 1; $i -ge 0; $i--) {
                if ($lines[$i] -match '\bevent=trace_end\b') {
                    $lines[$i] = [regex]::Replace($lines[$i], '\blines=\d+', "lines=$i"); break
                }
            }
        }
        [System.IO.File]::WriteAllText($f.FullName, (($lines -join $eol) + $eol), [System.Text.Encoding]::GetEncoding(28591))
        $changed++
        Write-Output ("MUTATED file={0} lines_before={1} lines_after={2}" -f $f.FullName, $before, $lines.Count)
    }
    if (-not $changed) { throw "No file matched -TraceGlob '$TraceGlob' under the copy." }
}

$argList = @('-NoProfile', '-NonInteractive', '-InputFormat', 'None', '-ExecutionPolicy', 'Bypass', '-File', $V3, '-ReplayDir', $replay) + @($Selector -split '\s+' | Where-Object { $_ })
# Child runs with redirected+closed stdin (never interactive) under a wall-clock timeout; on expiry only this child's tree is killed.
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
$psi.Arguments = (($argList | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } }) -join ' ')
$psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
$psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
$proc = [System.Diagnostics.Process]::Start($psi)
$proc.StandardInput.Close()
$outTask = $proc.StandardOutput.ReadToEndAsync(); $errTask = $proc.StandardError.ReadToEndAsync()
$hung = -not $proc.WaitForExit($TimeoutSec * 1000)
if ($hung) {
    & taskkill.exe /T /F /PID $proc.Id 2>&1 | Out-Null
    [void]$proc.WaitForExit(10000)
    [void][System.Threading.Tasks.Task]::WaitAll(@($outTask, $errTask), 10000)
}
$text = ''
if ($outTask.IsCompleted) { $text += $outTask.Result }
if ($errTask.IsCompleted) { $text += "`n" + $errTask.Result }
$out = @($text -split "`r?`n" | Where-Object { $_ -ne '' })
$code = if ($hung) { 124 } else { $proc.ExitCode }
$passed = ($code -eq 0) -and (@($out | Where-Object { $_ -match '^HARNESS_SUMMARY\s+passed=\d+\s+failed=0' }).Count -gt 0)
$first = $out | Where-Object { $_ -match '^HARNESS_FAILURE' } | Select-Object -First 1
if (-not $first) {
    # an uncaught `throw` in V3 prints its message, then the PowerShell error block (starts with 'En linea' / 'At line' / 'At C:')
    $arr = @($out)
    for ($i = 1; $i -lt $arr.Count; $i++) {
        if ($arr[$i] -match '^(En l.nea|En C:|At line|At C:)' -and $arr[$i - 1].Trim()) { $first = $arr[$i - 1].Trim(); break }
    }
}
if (-not $first) { $first = $out | Where-Object { $_ -match '\bFAIL\b|Exception' } | Select-Object -First 1 }
if (-not $first) { $first = '-' }
$verdict = if ($hung) { 'HUNG' } elseif ($passed) { 'PASS' } else { 'FAIL' }
if ($hung) { $first = "HUNG_TIMEOUT after ${TimeoutSec}s (child process tree killed); last output: " + $(if (@($out).Count) { @($out)[-1] } else { '-' }) }
Write-Output ("VERDICT={0} V2_EXIT={1} first_failure={2} REPLAY_DIR={3}" -f $verdict, $code, $first, $replay)
if ($Expect) { if ($verdict -eq $Expect) { exit 0 } else { exit 1 } }
exit $code
