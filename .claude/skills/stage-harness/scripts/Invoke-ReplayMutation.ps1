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
       HostBindExtra|HostBindMissing|HostBindRelabel   E1.11c, add-on log: one extra / one missing host bind_targets in present
                            -Text <n>, or the last add-on window bind re-labelled as a host bind of present <n>; bind sequence
                            numbers, the callback total and the window summary stay consistent
       CensusGrowth         E1.11c, add-on log: handle growth in the census, -Text driver:every=<m> | driver:step=<n>@<cycle> |
                            driver:two=<a>,<b> (one more thread from cycle a, another from cycle b) | alpc:sawtooth (per type counts, handle totals and handles_after stay consistent)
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
    [ValidateSet('None', 'DeleteLines', 'InsertBeforeTraceEnd', 'ReplaceText', 'HostBindExtra', 'HostBindMissing', 'HostBindRelabel', 'CensusGrowth')][string]$Mutation = 'None',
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
if (($Mutation -like 'HostBind*' -or $Mutation -eq 'CensusGrowth') -and -not $Text) { throw "-Text is required for $Mutation" }

# E1.11c host-bind mutations. Lines are changed in place; throws when the log does not hold what the mutation needs.
function Edit-HostBinds($lines, $kind, [int]$present) {
    $bindEvent = '\bevent=(bind_targets|bind_target|bound_view|bound_view_sample|diagnostic_bind_time) sequence=(\d+)\b'
    $total = 0; foreach ($l in $lines) { if ($l -match '\bevent=addon_detach .*target_bind_callbacks=(\d+)') { $total = [int]$Matches[1] } }
    if (-not $total) { throw 'no addon_detach target_bind_callbacks in the log' }
    $first = -1; for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match "\bevent=bind_targets sequence=\d+ .* present_counter=$present detail=1") { $first = $i; break } }
    if ($first -lt 0) { throw "no bind_targets in present $present" }
    $template = $lines[$first]
    if ($kind -eq 'HostBindMissing') {
        $null = $template -match 'sequence=(\d+)'; $gone = [int]$Matches[1]
        for ($i = $lines.Count - 1; $i -ge 0; $i--) {
            if ($lines[$i] -notmatch $bindEvent) { continue }
            $seq = [int]$Matches[2]
            if ($seq -eq $gone) { $lines.RemoveAt($i) } elseif ($seq -gt $gone) { $lines[$i] = $lines[$i] -replace " sequence=$seq\b", " sequence=$($seq - 1)" }
        }
        $newTotal = $total - 1
    }
    else {
        $newTotal = $total + 1
        if ($kind -eq 'HostBindRelabel') {
            $window = -1; for ($i = $lines.Count - 1; $i -ge 0; $i--) { if ($lines[$i] -match '\bevent=addon_upscale_window_bind ') { $window = $i; break } }
            if ($window -lt 0) { throw 'no addon_upscale_window_bind line' }
            $lines.RemoveAt($window)
            for ($i = 0; $i -lt $lines.Count; $i++) {
                if ($lines[$i] -match '(\bevent=addon_upscale_window_summary windows=\d+ bind_targets=)(\d+)') { $lines[$i] = $lines[$i].Replace($Matches[0], $Matches[1] + ([int]$Matches[2] - 1)) }
            }
        }
        $added = $template -replace 'sequence=\d+', "sequence=$newTotal" -replace 'target_count=\d+', 'target_count=0' -replace 'depth_view=0x[0-9A-Fa-f]+', 'depth_view=0x0'
        $time = $null; foreach ($l in $lines) { if ($l -match '\bevent=diagnostic_bind_time sequence=\d+ ') { $time = $l -replace 'sequence=\d+', "sequence=$newTotal"; break } }
        if (-not $time) { throw 'no diagnostic_bind_time line' }
        $lines.Insert($first + 1, $added); $lines.Insert($first + 2, $time)
    }
    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '\bevent=addon_detach ') { $lines[$i] = $lines[$i] -replace "target_bind_callbacks=$total\b", "target_bind_callbacks=$newTotal" } }
}

# E1.11c census mutations: add k(cycle) driver threads (Thread, Semaphore, Timer and owner) or k(cycle) ALPC ports.
function Edit-CensusGrowth($lines, [string]$spec) {
    # E1.14b: type:<Name>=<delta>@<cycle> changes the count of one handle type (and the total) from that cycle on.
    if ($spec -match '^type:([A-Za-z]+)=(-?\d+)@(\d+)$') {
        $name = $Matches[1]; $delta = [int]$Matches[2]; $from = [int]$Matches[3]; $done = 0
        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -notmatch '\bevent=addon_upscale_census cycle=(\d+) handles=(\d+) ' -or [int]$Matches[1] -lt $from) { continue }
            $handles = [int]$Matches[2]
            if ($lines[$i] -notmatch "(?<=types=(\S*,)?)\b${name}:(\d+)") { throw "census line without type $name" }
            $count = [int]$Matches[2]
            $lines[$i] = ([regex]"\b${name}:$count\b").Replace($lines[$i], "${name}:$($count + $delta)", 1) -replace " handles=$handles ", " handles=$($handles + $delta) "
            $done++
        }
        if (-not $done) { throw "no census line from cycle $from" }
        return
    }
    if ($spec -notmatch '^(?:driver:every=(\d+)|driver:step=(\d+)@(\d+)|driver:two=(\d+),(\d+)|alpc:sawtooth)$') { throw "unknown CensusGrowth spec '$spec'" }
    $every = [int]$Matches[1]; $stepSize = [int]$Matches[2]; $stepAt = [int]$Matches[3]; $twoA = [int]$Matches[4]; $twoB = [int]$Matches[5]; $alpc = $spec -eq 'alpc:sawtooth'
    $lastAdded = 0; $seen = 0
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -notmatch '\bevent=addon_upscale_census cycle=(\d+) handles=(\d+) ') { continue }
        $cycle = [int]$Matches[1]; $handles = [int]$Matches[2]; $seen++
        $k = if ($every) { if ($cycle -gt 30) { [math]::Floor($cycle / $every) - [math]::Floor(30 / $every) } else { 0 } }
             elseif ($twoA) { [int]($cycle -ge $twoA) + [int]($cycle -ge $twoB) }
             elseif ($stepSize) { if ($cycle -ge $stepAt) { $stepSize } else { 0 } }
             else { if (@(4, 5, 6) -contains [math]::Floor($cycle / 10) -and ($cycle % 10) -lt 5) { 1 } else { 0 } }
        $names = if ($alpc) { @('ALPC_Port') } else { @('Thread', 'Semaphore', 'Timer', 'nvwgf2umx\.dll') }
        $line = $lines[$i]
        foreach ($name in $names) {
            $m = [regex]::Match($line, "([=,]${name}:)(\d+)")
            if (-not $m.Success) { throw "census cycle $cycle has no $name entry" }
            $line = $line.Substring(0, $m.Groups[2].Index) + ([int]$m.Groups[2].Value + $k) + $line.Substring($m.Groups[2].Index + $m.Groups[2].Length)
        }
        $added = $(if ($alpc) { $k } else { 3 * $k })
        $lines[$i] = $line -replace " handles=$handles ", " handles=$($handles + $added) "
        if ($cycle -eq 100) { $lastAdded = $added }
    }
    if ($seen -ne 100) { throw "expected 100 census lines, saw $seen" }
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match '\bevent=addon_upscale_create result=ok .* handles_after=(\d+) ') { $lines[$i] = $lines[$i] -replace 'handles_after=\d+', "handles_after=$([int]$Matches[1] + $lastAdded)" }
    }
}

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
            { $_ -like 'HostBind*' } { Edit-HostBinds $lines $Mutation ([int]$Text) }
            'CensusGrowth' { Edit-CensusGrowth $lines $Text }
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
# E1.13: with -ContinueOnError V3 reports a failed case as one 'HARNESS_FAILURE <case>: <message>' line (same exit code and verdict).
# Without it the throw is printed as a PowerShell error block wrapped at the console width and only the tail of the message was kept.
if ($argList -notcontains '-ContinueOnError') { $argList += '-ContinueOnError' }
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
        if ($arr[$i] -match '^(En l.nea|En C:|At line|At C:)' -and $arr[$i - 1].Trim()) {
            # errors outside the case loop: join the wrapped lines back up to the previous harness output line
            $j = $i - 1
            while ($j -gt 0 -and $arr[$j - 1] -cnotmatch '^(PASS |WARNING|ADVERTENCIA|[A-Z][A-Z0-9_]{3,}[ =\[])') { $j-- }
            $first = (($arr[$j..($i - 1)] -join '') -replace '\s+', ' ').Trim(); break
        }
    }
}
if (-not $first) { $first = $out | Where-Object { $_ -match '\bFAIL\b|Exception' } | Select-Object -First 1 }
if (-not $first -or ($passed -and -not $hung)) { $first = '-' }
$verdict = if ($hung) { 'HUNG' } elseif ($passed) { 'PASS' } else { 'FAIL' }
if ($hung) { $first = "HUNG_TIMEOUT after ${TimeoutSec}s (child process tree killed); last output: " + $(if (@($out).Count) { @($out)[-1] } else { '-' }) }
Write-Output ("VERDICT={0} V2_EXIT={1} first_failure={2} REPLAY_DIR={3}" -f $verdict, $code, $first, $replay)
if ($Expect) { if ($verdict -eq $Expect) { exit 0 } else { exit 1 } }
exit $code
