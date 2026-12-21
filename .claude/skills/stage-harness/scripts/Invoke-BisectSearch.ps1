<#
.SYNOPSIS
  Finds the first bad commit with `git bisect run` inside a SEPARATE git worktree. Search only: it never reverts, resets,
  checks out or pushes anything in the user's working tree.

.DESCRIPTION
  1. Creates a detached worktree of -Bad under %TEMP%\bisect-wt-<stamp> (`git worktree add --detach`).
  2. Runs `git bisect start <bad> <good>` and `git bisect run powershell -File <TestScript> <worktree>` INSIDE that worktree
     (bisect refs are per-worktree; the user's repo keeps its HEAD, index and files).
  3. Prints  BISECT_RESULT first_bad=<sha> subject=<...>  and the commit's diffstat (`git show --stat`).
  4. Always cleans up: `git bisect reset` in the worktree, `git worktree remove --force`, `git worktree prune`.
  Test script contract (like git bisect run): exit 0 = good, 1..124 = bad, 125 = skip; its first argument is the worktree path
  (test the files there). Deciding what to do with the culprit (revert / fix forward) is always the user's call.

.PARAMETER Good       Known good commit (any ref).
.PARAMETER Bad        Known bad commit (default HEAD).
.PARAMETER Repo       ROOT (the add-on repo) or DEMO (external\Probe-Diagnostics-ngx_dlss_demo), or a path to a git repo.
.PARAMETER TestScript A .ps1 following the contract above.

.EXAMPLE
  powershell -NoProfile -File Invoke-BisectSearch.ps1 -Good 1fe55b2 -Bad 6a93087 -Repo DEMO -TestScript .\test.ps1
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Good,
    [string]$Bad = 'HEAD',
    [Parameter(Mandatory)][string]$Repo,
    [Parameter(Mandatory)][string]$TestScript
)
$ErrorActionPreference = 'Stop'
$d = $PSScriptRoot
while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
if (-not $d) { throw 'Cannot locate ROOT.' }
$repoDir = switch ($Repo.ToUpperInvariant()) {
    'ROOT' { $d }
    'DEMO' { Join-Path $d 'external\Probe-Diagnostics-ngx_dlss_demo' }
    default { $Repo }
}
if (-not (Test-Path -LiteralPath $repoDir -PathType Container)) { throw "Repo not found: $repoDir" }
if (-not (Test-Path -LiteralPath $TestScript -PathType Leaf)) { throw "TestScript not found: $TestScript" }
$testFull = (Resolve-Path -LiteralPath $TestScript).Path
function Invoke-Git([string]$dir, [string[]]$gitArgs) {
    $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $o = & git -C $dir @gitArgs 2>&1 | ForEach-Object { "$_" }
    $code = $LASTEXITCODE
    $ErrorActionPreference = $old
    return [pscustomobject]@{ Out = @($o); Exit = $code }
}
foreach ($c in @($Good, $Bad)) { if ((Invoke-Git $repoDir @('rev-parse', '--verify', '--quiet', "$c^{commit}")).Exit -ne 0) { throw "Unknown commit: $c" } }
$goodSha = (Invoke-Git $repoDir @('rev-parse', $Good)).Out[0]
$badSha = (Invoke-Git $repoDir @('rev-parse', $Bad)).Out[0]
$wt = Join-Path $env:TEMP ('bisect-wt-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + $PID)
$added = Invoke-Git $repoDir @('worktree', 'add', '--detach', $wt, $badSha)
if ($added.Exit -ne 0) { throw "git worktree add failed: $($added.Out -join ' | ')" }
$first = $null; $subject = ''; $stat = @(); $log = @()
try {
    Write-Output "BISECT_START repo=$repoDir good=$goodSha bad=$badSha worktree=$wt"
    $s = Invoke-Git $wt @('bisect', 'start', $badSha, $goodSha)
    if ($s.Exit -ne 0) { throw "git bisect start failed: $($s.Out -join ' | ')" }
    $run = Invoke-Git $wt @('bisect', 'run', 'powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $testFull, $wt)
    $log = $run.Out
    foreach ($l in $log) { if ($l -match '^([0-9a-f]{40}) is the first .?bad.? commit') { $first = $Matches[1] } }
    if ($first) {
        $subject = (Invoke-Git $wt @('log', '-1', '--format=%s', $first)).Out -join ' '
        $stat = (Invoke-Git $wt @('show', '--stat', '--format=%h %an %ad%n%s', '--date=short', $first)).Out
    }
} finally {
    [void](Invoke-Git $wt @('bisect', 'reset'))
    $rm = Invoke-Git $repoDir @('worktree', 'remove', '--force', $wt)
    [void](Invoke-Git $repoDir @('worktree', 'prune'))
    if (Test-Path -LiteralPath $wt) { Write-Output "BISECT_CLEANUP_WARNING worktree still present: $wt ($($rm.Out -join ' | '))" } else { Write-Output "BISECT_CLEANUP worktree_removed=true" }
}
if ($first) {
    Write-Output "BISECT_RESULT first_bad=$($first.Substring(0, 7)) full=$first subject=$subject"
    $stat | ForEach-Object { Write-Output "  $_" }
    Write-Output 'BISECT_NOTE search only: nothing was reverted/reset/pushed. Ask the user whether to revert or fix forward.'
    exit 0
}
Write-Output 'BISECT_RESULT first_bad=NONE (bisect did not converge; log follows)'
$log | Select-Object -Last 15 | ForEach-Object { Write-Output "  $_" }
exit 1
