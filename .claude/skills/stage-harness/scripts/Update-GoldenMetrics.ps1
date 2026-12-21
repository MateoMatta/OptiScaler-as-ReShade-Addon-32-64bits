<#
.SYNOPSIS
  (Re)creates references\golden-metrics.json from known-good runs. Run ONLY on explicit decision (it redefines "good").

.DESCRIPTION
  Extracts the metrics of each run with the same parser as Compare-RunMetrics.ps1 (_RunMetrics.ps1) and stores them as profiles:
  -Cycle <run>  profile "cycle" (the mandatory cycle: -SceneJitterOnly -SceneCoverageCapture)
  -Suite <run>  profile "suite" (the full suite)
  Each profile keeps source_run, the case list (used to pick the profile automatically) and every metric (informational ones too:
  Compare-RunMetrics.ps1 -Golden classifies them with the same rules). Existing profiles not given on the command line are kept.

.EXAMPLE
  powershell -NoProfile -File Update-GoldenMetrics.ps1 -Cycle run-20261221-081933 -Suite run-20261221-082126
#>
[CmdletBinding()]
param(
    [string]$Cycle = '',
    [string]$Suite = '',
    [string]$RunsRoot = '',
    [string]$GoldenFile = ''
)
$ErrorActionPreference = 'Stop'
if (-not $Cycle -and -not $Suite) { throw 'Give -Cycle <run> and/or -Suite <run>.' }
if (-not $RunsRoot) {
    $d = $PSScriptRoot
    while ($d -and -not (Test-Path -LiteralPath (Join-Path $d 'unified-dx11-harness.ps1'))) { $d = Split-Path -Parent $d }
    if (-not $d) { throw 'Cannot locate ROOT; pass -RunsRoot.' }
    $RunsRoot = Join-Path $d 'harness-runs'
}
if (-not $GoldenFile) { $GoldenFile = Join-Path (Split-Path -Parent $PSScriptRoot) 'references\golden-metrics.json' }
. (Join-Path $PSScriptRoot '_RunMetrics.ps1')
function Resolve-Run([string]$r) {
    if (Test-Path -LiteralPath $r -PathType Container) { return (Resolve-Path -LiteralPath $r).Path }
    $p = Join-Path $RunsRoot $r
    if (Test-Path -LiteralPath $p -PathType Container) { return (Resolve-Path -LiteralPath $p).Path }
    throw "Run folder not found: $r"
}
$profiles = [ordered]@{}
if (Test-Path -LiteralPath $GoldenFile) {
    $old = [System.IO.File]::ReadAllText($GoldenFile) | ConvertFrom-Json
    foreach ($p in $old.profiles.PSObject.Properties) {
        $m = [ordered]@{}; foreach ($x in $p.Value.metrics.PSObject.Properties) { $m[$x.Name] = [string]$x.Value }
        $profiles[$p.Name] = [ordered]@{ source_run = [string]$p.Value.source_run; cases = @($p.Value.cases); metrics = $m }
    }
}
foreach ($pair in @(@('cycle', $Cycle), @('suite', $Suite))) {
    if (-not $pair[1]) { continue }
    $run = Resolve-Run $pair[1]
    $m = Get-Metrics $run
    if (-not $m.Count) { throw "no metrics parsed from $run" }
    $cases = @($m.Keys | ForEach-Object { if ($_ -match '^PASS\[case=([^\]]+)\]') { $Matches[1] } } | Sort-Object -Unique)
    $profiles[$pair[0]] = [ordered]@{ source_run = (Split-Path -Leaf $run); cases = $cases; metrics = $m }
}
$sb = New-Object System.Text.StringBuilder
[void]$sb.Append("{`r`n""version"": 1,`r`n""comment"": ""golden-metrics.json: reference metrics of known-good runs (Update-GoldenMetrics.ps1). Compare with Compare-RunMetrics.ps1 -Golden -Candidate <run>. Same strict/informational/tolerance rules as run-vs-run."",`r`n""generated"": ""$(Get-Date -Format 'yyyy-MM-dd HH:mm')"",`r`n""profiles"": {`r`n")
$pn = @($profiles.Keys)
for ($i = 0; $i -lt $pn.Count; $i++) {
    $p = $profiles[$pn[$i]]
    [void]$sb.Append(" ""$($pn[$i])"": {`r`n  ""source_run"": ""$($p.source_run)"",`r`n  ""cases"": [" + ((@($p.cases) | ForEach-Object { '"' + $_ + '"' }) -join ',') + "],`r`n  ""metrics"": {`r`n")
    $keys = @($p.metrics.Keys)
    for ($k = 0; $k -lt $keys.Count; $k++) {
        $v = ([string]$p.metrics[$keys[$k]]).Replace('\', '\\').Replace('"', '\"')
        $kk = $keys[$k].Replace('\', '\\').Replace('"', '\"')
        [void]$sb.Append("   ""$kk"": ""$v""" + $(if ($k -lt $keys.Count - 1) { ',' } else { '' }) + "`r`n")
    }
    [void]$sb.Append("  }`r`n }" + $(if ($i -lt $pn.Count - 1) { ',' } else { '' }) + "`r`n")
}
[void]$sb.Append("}`r`n}`r`n")
[System.IO.File]::WriteAllText($GoldenFile, $sb.ToString(), (New-Object System.Text.ASCIIEncoding))
$null = [System.IO.File]::ReadAllText($GoldenFile) | ConvertFrom-Json
Write-Output ("GOLDEN_METRICS file={0} profiles={1} ({2})" -f $GoldenFile, $pn.Count, (($pn | ForEach-Object { "$_=$($profiles[$_].source_run):$($profiles[$_].metrics.Count)" }) -join ' '))
